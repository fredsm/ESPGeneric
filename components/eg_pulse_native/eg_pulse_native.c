#include "eg_pulse_native.h"
#include "driver/gpio.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_pulse_native_t)<=88,"pulse session budget");
#endif
#define LIMIT 30000
#define MAX_GATE_US UINT64_C(2000000)
static esp_err_t start_hw(void *context)
{
    eg_pulse_native_t *p=context;
    const pcnt_unit_config_t u={.low_limit=-LIMIT,.high_limit=LIMIT,.flags.accum_count=true};
    esp_err_t e=pcnt_new_unit(&u,&p->unit);if(e)return e;
    const pcnt_chan_config_t c={.edge_gpio_num=p->driver.device->config.gpio.pin,.level_gpio_num=-1};
    p->gpio=true;
    e=pcnt_new_channel(p->unit,&c,&p->channel);if(e)return e;
    bool inverted=p->driver.device->config.gpio.active_low!=0;
    e=pcnt_channel_set_edge_action(p->channel,inverted?PCNT_CHANNEL_EDGE_ACTION_HOLD:PCNT_CHANNEL_EDGE_ACTION_INCREASE,
        inverted?PCNT_CHANNEL_EDGE_ACTION_INCREASE:PCNT_CHANNEL_EDGE_ACTION_HOLD);
    if(!e)e=pcnt_channel_set_level_action(p->channel,PCNT_CHANNEL_LEVEL_ACTION_KEEP,PCNT_CHANNEL_LEVEL_ACTION_KEEP);
    if(!e)e=pcnt_unit_add_watch_point(p->unit,LIMIT);
    if(!e)e=pcnt_unit_add_watch_point(p->unit,-LIMIT);
    if(!e){e=pcnt_unit_enable(p->unit);if(!e)p->enabled=true;}
    return e;
}
static esp_err_t stop_hw(void *context)
{
    eg_pulse_native_t *p=context;esp_err_t e;
    if(p->fault)return p->fault;
    if(p->running){e=pcnt_unit_stop(p->unit);if(e)return e;p->running=false;}
    if(p->enabled){e=pcnt_unit_disable(p->unit);if(e)return e;p->enabled=false;}
    if(p->channel){e=pcnt_del_channel(p->channel);if(e)return e;p->channel=NULL;}
    if(p->unit){e=pcnt_del_unit(p->unit);if(e)return e;p->unit=NULL;}
    if(p->gpio){
        const gpio_config_t gpio={.pin_bit_mask=UINT64_C(1)<<p->driver.device->config.gpio.pin,.mode=GPIO_MODE_DISABLE,
            .pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
        e=gpio_config(&gpio);if(e)return e;p->gpio=false;
    }
    return ESP_OK;
}
static const eg_driver_ops_t ops={.start=start_hw,.stop=stop_hw};
esp_err_t eg_pulse_native_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_pulse_native_t *p=context;
    if(!p || !p->resources || !d || !d->id || !d->driver || eg_board_find_device(d->id)!=d ||
       d->kind!=EG_BOARD_GPIO || !d->peripheral || strcmp(d->driver,"pulse-native") ||
       d->config.gpio.output || d->config.gpio.pull!=EG_BOARD_PULL_NONE ||
       d->config.gpio.native_setting<10 || d->config.gpio.native_setting>1000 ||
       !eg_board_gpio_assignable(d->config.gpio.pin) || !GPIO_IS_VALID_GPIO(d->config.gpio.pin))
        return ESP_ERR_INVALID_ARG;
    return eg_driver_start_device(&p->driver,p->resources,owner,d->id,d->driver,NULL,&ops,p);
}
esp_err_t eg_pulse_native_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_pulse_native_t *p=context;
    if(!out || (kind!=EG_MEASURE_FREQUENCY_HZ && kind!=EG_MEASURE_PULSE_COUNT))return ESP_ERR_INVALID_ARG;
    if(!p || p->driver.state!=EG_DRIVER_ACTIVE || p->fault || !p->enabled ||
       eg_resources_owner(p->resources,(eg_resource_key_t){EG_RESOURCE_GPIO,p->driver.device->config.gpio.pin})!=p->driver.owner)
        return ESP_ERR_INVALID_STATE;
    uint64_t gate=(uint64_t)p->driver.device->config.gpio.native_setting*1000u;
    if(!p->running){
        if(now>=UINT64_MAX-gate)return ESP_ERR_INVALID_ARG;
        esp_err_t e=pcnt_unit_clear_count(p->unit);if(e)return e;
        e=pcnt_unit_start(p->unit);if(e)return e;
        p->running=true;p->started_us=now;p->kind=(uint8_t)kind;
    }
    if(now<p->started_us || p->kind!=(uint8_t)kind)return ESP_ERR_INVALID_ARG;
    uint64_t elapsed=now-p->started_us;
    if(elapsed<gate){out->next_due_us=p->started_us+gate;return ESP_OK;}
    esp_err_t e=pcnt_unit_stop(p->unit);
    if(e){p->fault=e;return e;}
    p->running=false;
    if(elapsed>MAX_GATE_US)return ESP_ERR_INVALID_RESPONSE;
    int count=0;e=pcnt_unit_get_count(p->unit,&count);if(e)return e;
    if(count<0)return ESP_ERR_INVALID_RESPONSE;
    uint64_t value=kind==EG_MEASURE_PULSE_COUNT?(uint64_t)count:((uint64_t)count*1000000u+elapsed/2u)/elapsed;
    if(value>INT32_MAX)return ESP_ERR_INVALID_RESPONSE;
    out->value=(int32_t)value;out->valid=true;return ESP_OK;
}
esp_err_t eg_pulse_native_close(void *context)
{
    eg_pulse_native_t *p=context;return p?eg_driver_stop(&p->driver):ESP_ERR_INVALID_ARG;
}
