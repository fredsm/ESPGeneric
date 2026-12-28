#include "eg_pwm_native.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_pwm_native_t)<=64,"PWM session budget");
#endif
#define MODE LEDC_LOW_SPEED_MODE
#define FULL 1024u
static uint8_t slot(const eg_pwm_native_t *p){return p->driver.device->config.gpio.native_slot;}
static bool off(const eg_pwm_native_t *p){return p->driver.device->config.gpio.active_low!=0;}
static uint32_t duty(const eg_pwm_native_t *p,uint16_t v)
{
    uint32_t level=(FULL*v+500u)/1000u;
    return off(p)?FULL-level:level;
}
static esp_err_t route(const eg_pwm_native_t *p,gpio_mode_t mode)
{
    const gpio_config_t cfg={.pin_bit_mask=UINT64_C(1)<<p->driver.device->config.gpio.pin,.mode=mode,
        .pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    return gpio_config(&cfg);
}
static esp_err_t start_hw(void *context)
{
    eg_pwm_native_t *p=context;const uint8_t pin=p->driver.device->config.gpio.pin;
    p->gpio=true;
    esp_err_t e=route(p,GPIO_MODE_DISABLE);
    if(!e)e=gpio_set_level(pin,off(p));
    if(!e)e=gpio_set_direction(pin,GPIO_MODE_OUTPUT);
    if(e)return e;
    const ledc_timer_config_t t={.speed_mode=MODE,.timer_num=slot(p),.duty_resolution=LEDC_TIMER_10_BIT,
        .freq_hz=p->driver.device->config.gpio.native_setting,.clk_cfg=LEDC_USE_XTAL_CLK};
    e=ledc_timer_config(&t);if(e)return e;p->timer=true;
    const ledc_channel_config_t c={.gpio_num=pin,.speed_mode=MODE,.channel=slot(p),.intr_type=LEDC_INTR_DISABLE,
        .timer_sel=slot(p),.duty=duty(p,0),.hpoint=0};
    p->channel=true;
    return ledc_channel_config(&c);
}
static esp_err_t stop_hw(void *context)
{
    eg_pwm_native_t *p=context;esp_err_t e=ESP_OK;
    if(p->channel){e=ledc_stop(MODE,slot(p),off(p));if(e)return e;p->channel=false;}
    if(p->timer){
        e=ledc_timer_pause(MODE,slot(p));if(e)return e;
        const ledc_timer_config_t t={.speed_mode=MODE,.timer_num=slot(p),.deconfigure=true};
        e=ledc_timer_config(&t);if(e)return e;p->timer=false;
    }
    if(p->gpio){e=route(p,GPIO_MODE_DISABLE);if(e)return e;p->gpio=false;}
    return ESP_OK;
}
static const eg_driver_ops_t ops={.start=start_hw,.stop=stop_hw};
esp_err_t eg_pwm_native_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_pwm_native_t *p=context;
    if(!p || !p->resources || !d || !d->id || !d->driver || eg_board_find_device(d->id)!=d ||
       !d->peripheral || d->kind!=EG_BOARD_GPIO || strcmp(d->driver,"pwm-native") ||
       !d->config.gpio.output || d->config.gpio.initial!=d->config.gpio.active_low ||
       d->config.gpio.pull!=EG_BOARD_PULL_NONE || d->config.gpio.native_slot<1 || d->config.gpio.native_slot>3 ||
       d->config.gpio.native_setting<50 || d->config.gpio.native_setting>20000 ||
       !eg_board_gpio_output_assignable(d->config.gpio.pin) || !GPIO_IS_VALID_OUTPUT_GPIO(d->config.gpio.pin))
        return ESP_ERR_INVALID_ARG;
    return eg_driver_start_device(&p->driver,p->resources,owner,d->id,d->driver,NULL,&ops,p);
}
esp_err_t eg_pwm_native_set(eg_pwm_native_t *p,uint16_t permille)
{
    if(permille>1000)return ESP_ERR_INVALID_ARG;
    if(!p || p->driver.state!=EG_DRIVER_ACTIVE || !p->channel ||
       eg_resources_owner(p->resources,(eg_resource_key_t){EG_RESOURCE_GPIO,p->driver.device->config.gpio.pin})!=p->driver.owner ||
       eg_resources_owner(p->resources,(eg_resource_key_t){EG_RESOURCE_PWM,slot(p)})!=p->driver.owner)
        return ESP_ERR_INVALID_STATE;
    esp_err_t e=ledc_set_duty(MODE,slot(p),duty(p,permille));
    return e?e:ledc_update_duty(MODE,slot(p));
}
esp_err_t eg_pwm_native_close(void *context)
{
    eg_pwm_native_t *p=context;return p?eg_driver_stop(&p->driver):ESP_ERR_INVALID_ARG;
}
