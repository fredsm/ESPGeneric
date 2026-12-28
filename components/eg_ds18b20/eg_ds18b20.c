#include "eg_ds18b20.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ds18b20_t)<=104,"DS18B20 session budget");
#endif
#define DELAY_US UINT64_C(800000)
#define MAX_AGE_US UINT64_C(1000000)
static esp_err_t command(eg_ds18b20_t *s,uint8_t cmd)
{return eg_onewire_write(&s->wire,&cmd,1);}
static esp_err_t select_rom(eg_ds18b20_t *s)
{
    esp_err_t e=eg_onewire_reset(&s->wire);
    if(!e)e=command(s,0x55);
    if(!e)e=eg_onewire_write(&s->wire,s->rom,8);
    return e;
}
esp_err_t eg_ds18b20_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_ds18b20_t *s=context;
    if(!s || !s->resources || !d || !d->id || !d->peripheral || d->kind!=EG_BOARD_GPIO ||
       eg_board_find_device(d->id)!=d || strcmp(d->driver,"sensor-ds18b20"))return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_onewire_open(&s->wire,s->resources,owner,d->id,"sensor-ds18b20");
    if(!e)e=eg_onewire_reset(&s->wire);
    /* Board certifies one externally powered device; Read ROM is NOT search. */
    if(!e)e=command(s,0x33);
    if(!e)e=eg_onewire_read(&s->wire,s->rom,sizeof(s->rom));
    if(!e && (s->rom[0]!=0x28 || eg_onewire_crc8(s->rom,7)!=s->rom[7]))e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=select_rom(s);
    if(!e)e=command(s,0xb4);
    bool external=false;if(!e)e=eg_onewire_read_bit(&s->wire,&external);
    if(!e && !external)e=ESP_ERR_NOT_SUPPORTED; /* never implement parasite strong pull-up */
    return e;
}
esp_err_t eg_ds18b20_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_ds18b20_t *s=context;
    if(!s || !out || kind!=EG_MEASURE_TEMPERATURE_MC)return ESP_ERR_INVALID_ARG;
    if(s->wire.driver.state!=EG_DRIVER_ACTIVE || s->wire.fault)return ESP_ERR_INVALID_STATE;
    if(!s->due_us){
        if(now>=UINT64_MAX-DELAY_US)return ESP_ERR_INVALID_ARG;
        esp_err_t e=select_rom(s);
        if(!e)e=command(s,0x44);
        bool done=true;if(!e)e=eg_onewire_read_bit(&s->wire,&done);
        if(!e && done)e=ESP_ERR_INVALID_RESPONSE; /* no observed conversion start */
        if(e)return e;
        s->started_us=now;s->due_us=now+DELAY_US;out->next_due_us=s->due_us;return ESP_OK;
    }
    if(now<s->started_us)return ESP_ERR_INVALID_ARG;
    if(now-s->started_us>MAX_AGE_US){s->due_us=0;return ESP_ERR_INVALID_RESPONSE;}
    if(now<s->due_us){out->next_due_us=s->due_us;return ESP_OK;}
    s->due_us=0;bool done=false;esp_err_t e=eg_onewire_read_bit(&s->wire,&done);
    if(!e && !done)e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=select_rom(s);
    if(!e)e=command(s,0xbe);
    uint8_t data[9];if(!e)e=eg_onewire_read(&s->wire,data,sizeof(data));
    if(e)return e;
    if(eg_onewire_crc8(data,8)!=data[8] || (data[4]&0x9fu)!=0x1fu ||
       data[5]!=0xff || data[6]!=0x0c || data[7]!=0x10)return ESP_ERR_INVALID_RESPONSE;
    uint16_t bits=(uint16_t)((uint16_t)data[1]<<8|data[0]);
    unsigned resolution=(data[4]>>5)&3u;
    bits&=(uint16_t)~((1u<<(3u-resolution))-1u);
    int32_t raw=bits<32768u?(int32_t)bits:(int32_t)bits-65536;
    if(raw< -880 || raw>2000)return ESP_ERR_INVALID_RESPONSE;
    int32_t n=raw*1000;out->value=(n>=0?n+8:n-8)/16;out->valid=true;return ESP_OK;
}
esp_err_t eg_ds18b20_close(void *context)
{
    eg_ds18b20_t *s=context;if(!s)return ESP_OK;
    esp_err_t e=eg_onewire_close(&s->wire);
    if(!e){s->started_us=0;s->due_us=0;memset(s->rom,0,sizeof(s->rom));}
    return e;
}
