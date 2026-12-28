#include "eg_backlight_pwm.h"
#include "eg_driver.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include <string.h>

typedef struct {
    eg_driver_t driver;
    eg_resources_t *resources;
    uint8_t owner;
    bool gpio, timer, channel;
} pwm_t;
static pwm_t pwm;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(pwm_t)<=64, "backlight PWM context budget");
#endif
#define MODE LEDC_LOW_SPEED_MODE
#define TIMER LEDC_TIMER_0
#define CHANNEL LEDC_CHANNEL_0
#define FULL 1024u
static bool off_level(const pwm_t *p) { return p->driver.device->config.gpio.active_low!=0; }
static uint32_t duty(const pwm_t *p, uint8_t percent)
{
    uint32_t value=(FULL*percent+50u)/100u;
    return off_level(p) ? FULL-value : value;
}
static esp_err_t route_gpio(const pwm_t *p, gpio_mode_t mode)
{
    gpio_config_t c={.pin_bit_mask=UINT64_C(1)<<p->driver.device->config.gpio.pin,
        .mode=mode,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,
        .intr_type=GPIO_INTR_DISABLE};
    return gpio_config(&c);
}
static esp_err_t start_hw(void *context)
{
    pwm_t *p=context;
    const int pin=p->driver.device->config.gpio.pin;
    p->gpio=true;
    esp_err_t e=route_gpio(p,GPIO_MODE_DISABLE);
    if (!e) e=gpio_set_level(pin,off_level(p));
    if (!e) e=gpio_set_direction(pin,GPIO_MODE_OUTPUT);
    if (e) return e;
    ledc_timer_config_t timer={.speed_mode=MODE,.timer_num=TIMER,.duty_resolution=LEDC_TIMER_10_BIT,
        .freq_hz=5000,.clk_cfg=LEDC_USE_XTAL_CLK};
    e=ledc_timer_config(&timer);
    if (e) return e;
    p->timer=true;
    ledc_channel_config_t channel={.gpio_num=pin,.speed_mode=MODE,.channel=CHANNEL,
        .intr_type=LEDC_INTR_DISABLE,.timer_sel=TIMER,.duty=duty(p,0),.hpoint=0};
    p->channel=true; /* SDK may have partially configured channel */
    return ledc_channel_config(&channel);
}
static esp_err_t stop_hw(void *context)
{
    pwm_t *p=context;
    esp_err_t e=ESP_OK;
    if (p->channel) {
        e=ledc_stop(MODE,CHANNEL,off_level(p));
        if (e) return e;
        p->channel=false;
    }
    if (p->timer) {
        e=ledc_timer_pause(MODE,TIMER);
        if (e) return e;
        ledc_timer_config_t timer={.speed_mode=MODE,.timer_num=TIMER,.deconfigure=true};
        e=ledc_timer_config(&timer);
        if (e) return e;
        p->timer=false;
    }
    if (p->gpio) {
        e=route_gpio(p,GPIO_MODE_DISABLE);
        if (e) return e;
        p->gpio=false;
    }
    return ESP_OK;
}
static const eg_driver_ops_t ops={.start=start_hw,.stop=stop_hw};
static esp_err_t start(void *context)
{
    pwm_t *p=context;
    return eg_driver_start_device(&p->driver,p->resources,p->owner,"backlight","backlight-pwm",NULL,&ops,p);
}
static esp_err_t set(void *context, uint8_t percent)
{
    pwm_t *p=context;
    if (percent>100) return ESP_ERR_INVALID_ARG;
    if (p->driver.state!=EG_DRIVER_ACTIVE || !p->channel ||
        eg_resources_owner(p->resources,(eg_resource_key_t){EG_RESOURCE_GPIO,p->driver.device->config.gpio.pin})!=p->owner)
        return ESP_ERR_INVALID_STATE;
    esp_err_t e=ledc_set_duty(MODE,CHANNEL,duty(p,percent));
    return e ? e : ledc_update_duty(MODE,CHANNEL);
}
static esp_err_t stop(void *context) { return eg_driver_stop(&((pwm_t *)context)->driver); }
static const eg_backlight_provider_t provider={.start=start,.set=set,.stop=stop,.context=&pwm};
const eg_backlight_provider_t *eg_backlight_pwm_provider(eg_resources_t *resources, unsigned owner)
{
    const eg_board_device_t *d=eg_board_find_device("backlight");
    if (!resources || owner>=EG_RESOURCE_OWNER_LIMIT || !eg_board_info()->routing_verified ||
        !d || d->kind!=EG_BOARD_GPIO || !d->driver || strcmp(d->driver,"backlight-pwm") ||
        d->config.gpio.output!=1 || d->config.gpio.active_low>1 ||
        d->config.gpio.initial!=d->config.gpio.active_low || d->config.gpio.pull!=EG_BOARD_PULL_NONE ||
        !eg_board_gpio_output_assignable(d->config.gpio.pin) || !GPIO_IS_VALID_OUTPUT_GPIO(d->config.gpio.pin))
        return NULL;
    if (pwm.resources && (pwm.resources!=resources || pwm.owner!=owner)) return NULL;
    pwm.resources=resources; pwm.owner=(uint8_t)owner;
    return &provider;
}
