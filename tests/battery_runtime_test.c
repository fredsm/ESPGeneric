#include <assert.h>
#include "eg_battery.h"
#include "eg_battery_adc.h"
#include "eg_board.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"

static uint64_t now=100;
uint64_t eg_system_uptime_us(void){return now;}
static eg_battery_t *active;
static eg_battery_sample_t reading;
static esp_err_t read_error,cleanup_error;
static unsigned reads,cleans;
static esp_err_t fake_read(void *context,eg_battery_sample_t *s)
{
    (void)context;
    ++reads;
    assert(!eg_battery_sleep_quiescent(active));
    assert(eg_battery_refresh(active)==ESP_ERR_INVALID_STATE);
    assert(eg_battery_shutdown(active)==ESP_ERR_INVALID_STATE);
    *s=reading;
    return read_error;
}
static esp_err_t fake_cleanup(void *context)
{
    (void)context;++cleans;assert(!eg_battery_sleep_quiescent(active));
    return cleanup_error;
}
static eg_battery_status_t status(eg_battery_t *m)
{
    eg_battery_status_t s;assert(!eg_battery_status(m,&s));return s;
}
static void generic(void)
{
    eg_battery_t m={0},empty={0};eg_capabilities_t caps;eg_event_bus_t events;
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER|EG_CAP_BATTERY));
    assert(!eg_battery_init(&empty,NULL,&caps,&events));
    assert(!status(&empty).available&&!status(&empty).valid);
    assert(eg_battery_refresh(&empty)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_battery_sleep_quiescent(&empty)&&!eg_battery_shutdown(&empty));
    const eg_battery_provider_t bad={.read=fake_read,.cleanup=fake_cleanup,.low_mv=3200};
    assert(eg_battery_init(&m,&bad,&caps,&events)==ESP_ERR_INVALID_ARG);
    const eg_battery_provider_t p={.read=fake_read,.cleanup=fake_cleanup,.low_mv=3500,.critical_mv=3200};
    events.dispatching=true;assert(eg_battery_init(&m,&p,&caps,&events)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(!eg_battery_init(&m,&p,&caps,&events));active=&m;
    assert(!reads&&!cleans&&status(&m).available&&!status(&m).valid&&!caps.ready);
    reading=(eg_battery_sample_t){.millivolts=3501,.source=EG_SOURCE_EXTERNAL};
    assert(!eg_battery_refresh(&m)&&status(&m).level==EG_BATTERY_NORMAL);
    assert(caps.ready==EG_CAP_BATTERY&&status(&m).valid&&eg_battery_sleep_quiescent(&m));
    now+=11;assert(status(&m).age_us==11);
    reading.millivolts=3500;assert(!eg_battery_refresh(&m)&&status(&m).level==EG_BATTERY_LOW);
    reading.millivolts=3200;assert(!eg_battery_refresh(&m)&&status(&m).level==EG_BATTERY_CRITICAL);
    reading=(eg_battery_sample_t){.source=EG_SOURCE_EXTERNAL,.presence=EG_BATTERY_ABSENT};
    assert(!eg_battery_refresh(&m)&&status(&m).level==EG_BATTERY_LEVEL_UNKNOWN);
    reading.millivolts=1234;assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE&&!status(&m).valid&&!caps.ready);
    reading=(eg_battery_sample_t){0};assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE);
    reading=(eg_battery_sample_t){.source=EG_SOURCE_BATTERY,.charge=EG_CHARGE_CHARGING};
    assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE);
    reading=(eg_battery_sample_t){.millivolts=3700};
    assert(!eg_battery_refresh(&m));
    --now;assert(!status(&m).valid);++now;
    read_error=ESP_FAIL;assert(eg_battery_refresh(&m)==ESP_FAIL&&!status(&m).valid);
    read_error=ESP_OK;cleanup_error=ESP_FAIL;
    assert(eg_battery_refresh(&m)==ESP_FAIL&&status(&m).cleanup_pending&&!status(&m).valid);
    assert(!eg_battery_sleep_quiescent(&m)&&eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE);
    assert(eg_battery_shutdown(&m)==ESP_ERR_INVALID_STATE);
    assert(eg_battery_cleanup(&m)==ESP_FAIL);
    cleanup_error=ESP_OK;assert(!eg_battery_cleanup(&m)&&!status(&m).valid);
    events.dispatching=true;assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;assert(!eg_battery_refresh(&m)&&!eg_battery_shutdown(&m));
    assert(!caps.ready&&!status(&m).valid&&!eg_battery_sleep_quiescent(&m));
}

#if TEST_P4
#define ADC_PIN 20
#else
#define ADC_PIN 5
#endif
#define SOURCE_PIN 11
static eg_board_battery_adc_t board={.pin=ADC_PIN,.external_pin=SOURCE_PIN,.divider_num=2,
    .divider_den=1,.max_mv=4400,.low_mv=3500,.critical_mv=3200,.battery_on_inactive=true};
static bool declared,wrong_unit;
static unsigned native_calls, samples, source_reads, deletes, restored;
static int adc_mv=1850,source=1;
static bool source_flip;
static unsigned faults;
enum { NEW_FAIL=1, CONFIG_FAIL=2, CAL_FAIL=4, READ_FAIL=8, CAL_DELETE_FAIL=16,
       ADC_DELETE_FAIL=32, RESTORE_FAIL=64, SOURCE_FAIL=128 };
struct adc_unit {int dummy;};struct adc_cal {int dummy;};
static struct adc_unit adc;static struct adc_cal cal;
static bool adc_open,cal_open;
const eg_board_battery_adc_t *eg_board_battery_adc(void){return declared ? &board : NULL;}
bool eg_board_gpio_assignable(unsigned pin){return pin==ADC_PIN||pin==SOURCE_PIN;}
bool eg_board_gpio_output_assignable(unsigned pin){(void)pin;return false;}
esp_err_t adc_oneshot_io_to_channel(int pin,adc_unit_t *unit,adc_channel_t *channel)
{assert(pin==ADC_PIN);*unit=wrong_unit?ADC_UNIT_2:ADC_UNIT_1;*channel=4;return ESP_OK;}
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *cfg,adc_oneshot_unit_handle_t *out)
{assert(cfg->unit_id==ADC_UNIT_1&&!adc_open);++native_calls;if(faults&NEW_FAIL)return ESP_FAIL;adc_open=true;*out=&adc;return ESP_OK;}
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t a,adc_channel_t ch,const adc_oneshot_chan_cfg_t *cfg)
{assert(a==&adc&&ch==4&&cfg->atten==ADC_ATTEN_DB_12&&adc_open);return faults&CONFIG_FAIL?ESP_FAIL:ESP_OK;}
esp_err_t adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t *cfg,adc_cali_handle_t *out)
{assert(cfg->unit_id==ADC_UNIT_1&&cfg->chan==4&&adc_open&&!cal_open);if(faults&CAL_FAIL)return ESP_ERR_NOT_SUPPORTED;cal_open=true;*out=&cal;return ESP_OK;}
esp_err_t adc_oneshot_get_calibrated_result(adc_oneshot_unit_handle_t a,adc_cali_handle_t c,adc_channel_t ch,int *mv)
{assert(a==&adc&&c==&cal&&ch==4&&adc_open&&cal_open);++samples;if(faults&READ_FAIL)return ESP_FAIL;*mv=adc_mv;return ESP_OK;}
esp_err_t adc_cali_delete_scheme_curve_fitting(adc_cali_handle_t c)
{assert(c==&cal&&cal_open);if(faults&CAL_DELETE_FAIL)return ESP_FAIL;cal_open=false;return ESP_OK;}
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t a)
{assert(a==&adc&&adc_open&&!cal_open);if(faults&ADC_DELETE_FAIL)return ESP_FAIL;adc_open=false;++deletes;return ESP_OK;}
esp_err_t gpio_config(const gpio_config_t *cfg)
{
    assert(cfg->pull_up_en==GPIO_PULLUP_DISABLE&&cfg->pull_down_en==GPIO_PULLDOWN_DISABLE);
    assert(cfg->pin_bit_mask==(UINT64_C(1)<<ADC_PIN)||cfg->pin_bit_mask==(UINT64_C(1)<<SOURCE_PIN));
    if(cfg->mode==GPIO_MODE_DISABLE){assert(!adc_open&&!cal_open);if(faults&RESTORE_FAIL)return ESP_FAIL;++restored;}
    else {assert(cfg->mode==GPIO_MODE_INPUT&&cfg->pin_bit_mask==(UINT64_C(1)<<SOURCE_PIN));if(faults&SOURCE_FAIL)return ESP_FAIL;}
    return ESP_OK;
}
int gpio_get_level(gpio_num_t pin){assert(pin==SOURCE_PIN);return source_flip ? (int)(++source_reads%2) : source;}
static void native(void)
{
    eg_resources_t r;eg_resource_policy_t policy={.gpio=(UINT64_C(1)<<ADC_PIN)|(UINT64_C(1)<<SOURCE_PIN),.controllers={[EG_RESOURCE_ADC-1]=1}};
    eg_resources_init(&r,&policy);
    assert(!eg_battery_adc_provider(&r,2)&&!native_calls);
    declared=true;
    const eg_battery_provider_t *p=eg_battery_adc_provider(&r,2);
    assert(p&&!native_calls&&!r.count&&!eg_battery_adc_provider(&r,2));
    eg_battery_t m={0};eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER|EG_CAP_BATTERY));
    assert(!eg_battery_init(&m,p,&caps,NULL));
    const eg_resource_key_t k={EG_RESOURCE_GPIO,ADC_PIN};
    assert(eg_resources_claim(&r,2,&k,1)); /* same owner must not steal claim */
    assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE&&!native_calls&&r.count==1);
    assert(eg_resources_release(&r,2,&k,1));
    const eg_resource_key_t unit={EG_RESOURCE_ADC,0};
    assert(eg_resources_claim(&r,3,&unit,1));
    assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE&&!native_calls&&r.count==1);
    assert(eg_resources_release(&r,3,&unit,1));
    wrong_unit=true;assert(eg_battery_refresh(&m)==ESP_ERR_NOT_SUPPORTED&&!r.count&&!native_calls);
    wrong_unit=false;
    assert(!eg_battery_refresh(&m)&&samples==4&&deletes==1&&restored==2&&!r.count);
    assert(status(&m).sample.millivolts==3700&&status(&m).sample.source==EG_SOURCE_EXTERNAL);
    assert(status(&m).sample.charge==EG_CHARGE_UNKNOWN&&status(&m).sample.presence==EG_BATTERY_PRESENCE_UNKNOWN);
    source=0;assert(!eg_battery_refresh(&m)&&status(&m).sample.source==EG_SOURCE_BATTERY);
    source_flip=true;assert(!eg_battery_refresh(&m)&&status(&m).sample.source==EG_SOURCE_UNKNOWN);source_flip=false;
    adc_mv=149;assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE&&!r.count);adc_mv=2300;
    assert(eg_battery_refresh(&m)==ESP_ERR_INVALID_STATE&&!r.count);adc_mv=1850;
    for (unsigned i=1;i<=READ_FAIL;i<<=1) {
        faults=i;assert(eg_battery_refresh(&m)!=ESP_OK&&!r.count&&!adc_open&&!cal_open);
    }
    faults=SOURCE_FAIL;assert(eg_battery_refresh(&m)==ESP_FAIL&&!r.count&&!adc_open);
    for (unsigned i=CAL_DELETE_FAIL;i<=RESTORE_FAIL;i<<=1) {
        faults=i;assert(eg_battery_refresh(&m)==ESP_FAIL&&r.count==3&&status(&m).cleanup_pending);
        assert(!eg_battery_sleep_quiescent(&m)&&eg_battery_shutdown(&m)==ESP_ERR_INVALID_STATE);
        faults=0;assert(!eg_battery_cleanup(&m)&&!r.count&&!adc_open&&!cal_open);
    }
    assert(!eg_battery_refresh(&m)&&!eg_battery_shutdown(&m)&&!caps.ready);
}
int main(void){generic();native();return 0;}
