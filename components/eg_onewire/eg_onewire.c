#include "eg_onewire.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_onewire_t)<=72,"native 1-Wire context budget");
#endif
static const eg_driver_ops_t ops;
static unsigned pin(const eg_onewire_t *s){return s->driver.device->config.gpio.pin;}
static bool owned(const eg_onewire_t *s)
{
    return s && s->driver.ops==&ops && s->driver.context==s && s->driver.device &&
           s->driver.resources && eg_resources_owner(s->driver.resources,(eg_resource_key_t){EG_RESOURCE_GPIO,pin(s)})==s->driver.owner;
}
static bool active(const eg_onewire_t *s){return owned(s) && s->driver.state==EG_DRIVER_ACTIVE && !s->fault;}
static esp_err_t config(const eg_onewire_t *s,gpio_mode_t mode)
{
    const gpio_config_t c={.pin_bit_mask=UINT64_C(1)<<pin(s),.mode=mode,.pull_up_en=GPIO_PULLUP_DISABLE,
                           .pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    return gpio_config(&c);
}
static esp_err_t start(void *ctx)
{
    eg_onewire_t *s=ctx;
    if(!owned(s))return ESP_ERR_INVALID_STATE;
    s->timing=(portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;s->fault=false;
    esp_err_t e=config(s,GPIO_MODE_DISABLE);
    if(!e)e=gpio_set_level(pin(s),1); /* release BEFORE enabling OD */
    if(!e)e=config(s,GPIO_MODE_INPUT_OUTPUT_OD);
    if(!e && gpio_get_level(pin(s))!=1)e=ESP_ERR_INVALID_RESPONSE;
    return e;
}
static esp_err_t stop(void *ctx)
{
    eg_onewire_t *s=ctx;if(!owned(s))return ESP_ERR_INVALID_STATE;
    esp_err_t e=gpio_set_level(pin(s),1);
    esp_err_t isolate=config(s,GPIO_MODE_DISABLE);
    if(!isolate)s->fault=false;
    return e?e:isolate;
}
static const eg_driver_ops_t ops={.start=start,.stop=stop};
esp_err_t eg_onewire_open(eg_onewire_t *s,eg_resources_t *r,uint8_t owner,const char *id,const char *driver)
{
    if(!s || !r || !id || !driver || (strcmp(driver,"onewire-native") && strcmp(driver,"sensor-ds18b20")))
        return ESP_ERR_INVALID_ARG;
    const eg_board_device_t *d=eg_board_find_device(id);
    if(!d || d->kind!=EG_BOARD_GPIO || strcmp(d->driver,driver) ||
       !d->config.gpio.output || d->config.gpio.initial!=1 || d->config.gpio.pull!=EG_BOARD_PULL_NONE ||
       d->config.gpio.active_low || !eg_board_gpio_output_assignable(d->config.gpio.pin) ||
       !GPIO_IS_VALID_OUTPUT_GPIO(d->config.gpio.pin) || !GPIO_IS_VALID_GPIO(d->config.gpio.pin))
        return ESP_ERR_INVALID_ARG;
    return eg_driver_start_device(&s->driver,r,owner,id,driver,NULL,&ops,s);
}
static esp_err_t release(eg_onewire_t *s)
{
    esp_err_t e=gpio_set_level(pin(s),1);if(e)s->fault=true;
    return e;
}
esp_err_t eg_onewire_reset(eg_onewire_t *s)
{
    if(!active(s))return ESP_ERR_INVALID_STATE;
    if(gpio_get_level(pin(s))!=1)return ESP_ERR_INVALID_RESPONSE;
    int64_t began=esp_timer_get_time();esp_err_t e=gpio_set_level(pin(s),0);
    if(!e)esp_rom_delay_us(500); /* do NOT hold critical section across reset low */
    portENTER_CRITICAL(&s->timing);
    esp_err_t up=release(s);int64_t elapsed=esp_timer_get_time()-began;
    if(!e && !up)esp_rom_delay_us(70);
    int level=(!e&&!up)?gpio_get_level(pin(s)):1;
    portEXIT_CRITICAL(&s->timing);
    esp_rom_delay_us(420);
    if(e || up)return e?e:up;
    if(elapsed<480 || elapsed>960 || gpio_get_level(pin(s))!=1)return ESP_ERR_INVALID_RESPONSE;
    return level==0?ESP_OK:level==1?ESP_ERR_NOT_FOUND:ESP_ERR_INVALID_RESPONSE;
}
static esp_err_t slot(eg_onewire_t *s,bool reading,bool bit,bool *out)
{
    if(!active(s))return ESP_ERR_INVALID_STATE;
    if(gpio_get_level(pin(s))!=1)return ESP_ERR_INVALID_RESPONSE;
    unsigned low=reading?3u:bit?5u:60u;
    portENTER_CRITICAL(&s->timing);
    int64_t began=esp_timer_get_time();esp_err_t e=gpio_set_level(pin(s),0);
    if(!e)esp_rom_delay_us(low);
    esp_err_t up=release(s);int64_t elapsed=esp_timer_get_time()-began;
    int level=1;
    if(reading && !e && !up){
        esp_rom_delay_us(7);level=gpio_get_level(pin(s));elapsed=esp_timer_get_time()-began;
    }
    portEXIT_CRITICAL(&s->timing);
    esp_rom_delay_us(reading?55u:bit?65u:10u);
    if(e || up)return e?e:up;
    if(elapsed<(reading?10:bit?1:60) || elapsed>(reading||bit?15:120) ||
       gpio_get_level(pin(s))!=1 || (reading && level!=0 && level!=1))return ESP_ERR_INVALID_RESPONSE;
    if(reading)*out=level!=0;
    return ESP_OK;
}
esp_err_t eg_onewire_read_bit(eg_onewire_t *s,bool *bit)
{
    if(!bit)return ESP_ERR_INVALID_ARG;
    *bit=false;return slot(s,true,false,bit);
}
esp_err_t eg_onewire_write(eg_onewire_t *s,const uint8_t *data,size_t count)
{
    if(!data || !count || count>EG_ONEWIRE_MAX_BYTES)return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<count;++i)for(unsigned b=0;b<8;++b){
        esp_err_t e=slot(s,false,(data[i]&(1u<<b))!=0,NULL);if(e)return e;
    }
    return ESP_OK;
}
esp_err_t eg_onewire_read(eg_onewire_t *s,uint8_t *data,size_t count)
{
    if(!data || !count || count>EG_ONEWIRE_MAX_BYTES)return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<count;++i){
        uint8_t v=0;
        for(unsigned b=0;b<8;++b){bool bit;esp_err_t e=eg_onewire_read_bit(s,&bit);if(e)return e;if(bit)v|=(uint8_t)(1u<<b);}
        data[i]=v;
    }
    return ESP_OK;
}
uint8_t eg_onewire_crc8(const uint8_t *data,size_t count)
{
    uint8_t crc=0;
    if(!data)return 0;
    for(size_t i=0;i<count;++i){crc^=data[i];for(unsigned b=0;b<8;++b)crc=(uint8_t)((crc>>1)^((crc&1u)?0x8cu:0));}
    return crc;
}
esp_err_t eg_onewire_close(eg_onewire_t *s)
{return s?eg_driver_stop(&s->driver):ESP_OK;}
