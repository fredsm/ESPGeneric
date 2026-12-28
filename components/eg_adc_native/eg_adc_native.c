#include "eg_adc_native.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_adc_native_t)<=80,"ADC session budget");
#endif
static const eg_resource_key_t unit_key={EG_RESOURCE_ADC,0};
static bool owns_pin(const eg_adc_native_t *a)
{
    return a->driver.device && eg_resources_owner(a->resources,(eg_resource_key_t){EG_RESOURCE_GPIO,a->driver.device->config.gpio.pin})==a->driver.owner;
}
static esp_err_t release_adc(eg_adc_native_t *a)
{
    if(a->fault)return a->fault;
    esp_err_t e=ESP_OK;
    if(a->claimed && (eg_resources_owner(a->resources,unit_key)!=a->driver.owner || !owns_pin(a)))e=ESP_ERR_INVALID_STATE;
    if(!e && a->cal){e=adc_cali_delete_scheme_curve_fitting(a->cal);if(!e)a->cal=NULL;}
    if(!e && a->adc){e=adc_oneshot_del_unit(a->adc);if(!e)a->adc=NULL;}
    if(!e && a->configured){
        const gpio_config_t pin={.pin_bit_mask=UINT64_C(1)<<a->driver.device->config.gpio.pin,
            .mode=GPIO_MODE_DISABLE,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
        e=gpio_config(&pin);if(!e)a->configured=false;
    }
    if(!e && a->claimed){
        if(!eg_resources_release(a->resources,a->driver.owner,&unit_key,1))e=ESP_ERR_INVALID_STATE;
        else a->claimed=false;
    }
    a->fault=e;return e;
}
static esp_err_t start_hw(void *context){(void)context;return ESP_OK;}
static esp_err_t stop_hw(void *context){return release_adc(context);}
static const eg_driver_ops_t ops={.start=start_hw,.stop=stop_hw};
esp_err_t eg_adc_native_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_adc_native_t *a=context;
    if(!a || !a->resources || !d || !d->id || !d->driver || eg_board_find_device(d->id)!=d ||
       d->kind!=EG_BOARD_GPIO || !d->peripheral || strcmp(d->driver,"adc-native") ||
       d->config.gpio.output || d->config.gpio.active_low || d->config.gpio.pull!=EG_BOARD_PULL_NONE ||
       !eg_board_gpio_assignable(d->config.gpio.pin) || eg_board_gpio_output_assignable(d->config.gpio.pin))
        return ESP_ERR_INVALID_ARG;
    if(a->fault || a->claimed || a->adc || a->cal || a->configured)return ESP_ERR_INVALID_STATE;
    adc_unit_t unit;adc_channel_t channel;
    esp_err_t e=adc_oneshot_io_to_channel(d->config.gpio.pin,&unit,&channel);
    if(e)return e;
    if(unit!=ADC_UNIT_1)return ESP_ERR_NOT_SUPPORTED;
    return eg_driver_start_device(&a->driver,a->resources,owner,d->id,d->driver,NULL,&ops,a);
}
esp_err_t eg_adc_native_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    (void)now;
    eg_adc_native_t *a=context;
    if(!out || kind!=EG_MEASURE_VOLTAGE_MV)return ESP_ERR_INVALID_ARG;
    if(!a || a->driver.state!=EG_DRIVER_ACTIVE || !owns_pin(a) || a->fault || a->claimed)return ESP_ERR_INVALID_STATE;
    /* Reject even a same-owner ADC lease; the battery provider uses this key. */
    if(eg_resources_owner(a->resources,unit_key)!=EG_RESOURCE_NO_OWNER ||
       !eg_resources_claim(a->resources,a->driver.owner,&unit_key,1))return ESP_ERR_INVALID_STATE;
    a->claimed=true;
    adc_unit_t unit;adc_channel_t channel;
    esp_err_t e=adc_oneshot_io_to_channel(a->driver.device->config.gpio.pin,&unit,&channel);
    if(!e && unit!=ADC_UNIT_1)e=ESP_ERR_NOT_SUPPORTED;
    const adc_oneshot_unit_init_cfg_t u={.unit_id=ADC_UNIT_1,.ulp_mode=ADC_ULP_MODE_DISABLE};
    if(!e)e=adc_oneshot_new_unit(&u,&a->adc);
    const adc_oneshot_chan_cfg_t ch={.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT};
    if(!e){a->configured=true;e=adc_oneshot_config_channel(a->adc,channel,&ch);}
    if(!e){
        const adc_cali_curve_fitting_config_t c={.unit_id=ADC_UNIT_1,.chan=channel,.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_DEFAULT};
        e=adc_cali_create_scheme_curve_fitting(&c,&a->cal);
    }
    uint32_t sum=0;
    for(unsigned i=0;!e && i<4;++i){
        int mv=0;e=adc_oneshot_get_calibrated_result(a->adc,a->cal,channel,&mv);
        if(!e && (mv<150 || mv>2450))e=ESP_ERR_INVALID_RESPONSE;
        if(!e)sum+=(uint32_t)mv;
    }
    esp_err_t cleanup=release_adc(a);
    if(e || cleanup)return e?e:cleanup;
    out->valid=true;out->value=(int32_t)((sum+2u)/4u);
    return ESP_OK;
}
esp_err_t eg_adc_native_close(void *context)
{
    eg_adc_native_t *a=context;
    return a?eg_driver_stop(&a->driver):ESP_ERR_INVALID_ARG;
}
