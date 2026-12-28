#include <assert.h>
#include "sdkconfig.h"
#include "eg_adc_native.h"
#include "eg_pwm_native.h"
#include "eg_pulse_native.h"
#include "eg_battery_adc.h"
#include "eg_backlight_pwm.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_SPI|EG_CAP_UART|EG_CAP_WIFI};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned pin){return pin<55;}
static unsigned adc_creates,adc_reads,adc_pin,adc_fault;
static bool adc_live,cal_live;
struct adc_unit{int dummy;};struct adc_cal{int dummy;};
static struct adc_unit adc;static struct adc_cal cal;
esp_err_t adc_oneshot_io_to_channel(int pin,adc_unit_t *u,adc_channel_t *ch)
{*u=ADC_UNIT_1;*ch=pin;return ESP_OK;}
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *u,adc_oneshot_unit_handle_t *h)
{assert(u->unit_id==ADC_UNIT_1&&!adc_live);++adc_creates;adc_live=true;*h=&adc;return ESP_OK;}
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t h,adc_channel_t ch,const adc_oneshot_chan_cfg_t *c)
{assert(h==&adc&&adc_live&&c->atten==ADC_ATTEN_DB_12);adc_pin=(unsigned)ch;return adc_fault==1?ESP_FAIL:ESP_OK;}
esp_err_t adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t *c,adc_cali_handle_t *h)
{assert(adc_live&&!cal_live&&(unsigned)c->chan==adc_pin);cal_live=true;*h=&cal;return ESP_OK;}
esp_err_t adc_oneshot_get_calibrated_result(adc_oneshot_unit_handle_t a,adc_cali_handle_t c,adc_channel_t ch,int *mv)
{assert(a==&adc&&c==&cal&&adc_live&&cal_live&&(unsigned)ch==adc_pin);++adc_reads;*mv=1850;return adc_fault==2?ESP_FAIL:ESP_OK;}
esp_err_t adc_cali_delete_scheme_curve_fitting(adc_cali_handle_t h)
{assert(h==&cal&&cal_live);if(adc_fault==3)return ESP_FAIL;cal_live=false;return ESP_OK;}
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t h)
{assert(h==&adc&&adc_live&&!cal_live);adc_live=false;return ESP_OK;}

static bool timers[4],channels[4];
static unsigned duty[4],freq[4],ledc_calls,ledc_fault;
esp_err_t gpio_config(const gpio_config_t *cfg){assert(cfg->pin_bit_mask);return ESP_OK;}
esp_err_t gpio_set_level(gpio_num_t pin,uint32_t v){assert(pin>=0&&v<=1);return ESP_OK;}
esp_err_t gpio_set_direction(gpio_num_t pin,gpio_mode_t m){assert(pin>=0&&m==GPIO_MODE_OUTPUT);return ESP_OK;}
int gpio_get_level(gpio_num_t pin){(void)pin;return 1;}
esp_err_t ledc_timer_config(const ledc_timer_config_t *t)
{unsigned n=(unsigned)t->timer_num;assert(n<4&&t->speed_mode==LEDC_LOW_SPEED_MODE);++ledc_calls;
 if(t->deconfigure){assert(timers[n]&&!channels[n]);timers[n]=false;}
 else {assert(!timers[n]);timers[n]=true;freq[n]=(unsigned)t->freq_hz;}return ESP_OK;}
esp_err_t ledc_channel_config(const ledc_channel_config_t *c)
{unsigned n=(unsigned)c->channel;assert(n<4&&c->timer_sel==(int)n&&timers[n]);channels[n]=true;duty[n]=c->duty;return ledc_fault==1?ESP_FAIL:ESP_OK;}
esp_err_t ledc_timer_pause(int mode,int n){assert(mode==LEDC_LOW_SPEED_MODE&&timers[n]);return ESP_OK;}
esp_err_t ledc_set_duty(int mode,int n,uint32_t d){assert(mode==LEDC_LOW_SPEED_MODE&&channels[n]&&d<=1024);duty[n]=d;return ESP_OK;}
esp_err_t ledc_update_duty(int mode,int n){assert(mode==LEDC_LOW_SPEED_MODE&&channels[n]);return ESP_OK;}
esp_err_t ledc_stop(int mode,int n,uint32_t v){assert(mode==LEDC_LOW_SPEED_MODE&&channels[n]&&v<=1);if(ledc_fault==2)return ESP_FAIL;channels[n]=false;return ESP_OK;}

struct pcnt_unit{int dummy;};struct pcnt_channel{int dummy;};
static struct pcnt_unit unit;static struct pcnt_channel channel;
static bool pcnt_alloc,pcnt_attached,pcnt_enabled,pcnt_running;
static unsigned watch,pcnt_starts,pcnt_stops,pcnt_fault;
static int pulse_count=123;
esp_err_t pcnt_new_unit(const pcnt_unit_config_t *u,pcnt_unit_handle_t *h)
{assert(!pcnt_alloc&&u->flags.accum_count&&u->high_limit==30000&&u->low_limit==-30000);pcnt_alloc=true;watch=0;*h=&unit;return ESP_OK;}
esp_err_t pcnt_new_channel(pcnt_unit_handle_t u,const pcnt_chan_config_t *c,pcnt_channel_handle_t *h)
{assert(u==&unit&&pcnt_alloc&&!pcnt_attached&&c->level_gpio_num==-1);if(pcnt_fault==1)return ESP_FAIL;pcnt_attached=true;*h=&channel;return ESP_OK;}
esp_err_t pcnt_channel_set_edge_action(pcnt_channel_handle_t c,pcnt_channel_edge_action_t a,pcnt_channel_edge_action_t b)
{assert(c==&channel&&a==PCNT_CHANNEL_EDGE_ACTION_INCREASE&&b==PCNT_CHANNEL_EDGE_ACTION_HOLD);return ESP_OK;}
esp_err_t pcnt_channel_set_level_action(pcnt_channel_handle_t c,pcnt_channel_level_action_t a,pcnt_channel_level_action_t b)
{assert(c==&channel&&a==PCNT_CHANNEL_LEVEL_ACTION_KEEP&&b==PCNT_CHANNEL_LEVEL_ACTION_KEEP);return ESP_OK;}
esp_err_t pcnt_unit_add_watch_point(pcnt_unit_handle_t u,int v){assert(u==&unit&&(v==30000||v==-30000));++watch;return ESP_OK;}
esp_err_t pcnt_unit_enable(pcnt_unit_handle_t u){assert(u==&unit&&watch==2);pcnt_enabled=true;return ESP_OK;}
esp_err_t pcnt_unit_disable(pcnt_unit_handle_t u){assert(u==&unit&&pcnt_enabled&&!pcnt_running);pcnt_enabled=false;return ESP_OK;}
esp_err_t pcnt_unit_clear_count(pcnt_unit_handle_t u){assert(u==&unit&&pcnt_enabled&&!pcnt_running);return ESP_OK;}
esp_err_t pcnt_unit_start(pcnt_unit_handle_t u){assert(u==&unit&&pcnt_enabled&&!pcnt_running);pcnt_running=true;++pcnt_starts;return ESP_OK;}
esp_err_t pcnt_unit_stop(pcnt_unit_handle_t u){assert(u==&unit&&pcnt_running);++pcnt_stops;if(pcnt_fault==2)return ESP_FAIL;pcnt_running=false;return ESP_OK;}
esp_err_t pcnt_unit_get_count(pcnt_unit_handle_t u,int *v){assert(u==&unit&&pcnt_enabled&&!pcnt_running);*v=pulse_count;return ESP_OK;}
esp_err_t pcnt_del_channel(pcnt_channel_handle_t c){assert(c==&channel&&pcnt_attached&&!pcnt_enabled);pcnt_attached=false;return ESP_OK;}
esp_err_t pcnt_del_unit(pcnt_unit_handle_t u){assert(u==&unit&&pcnt_alloc&&!pcnt_attached&&!pcnt_enabled);pcnt_alloc=false;return ESP_OK;}

int main(void)
{
    assert(!eg_board_init());
    eg_resources_t r;
    eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask,.controllers={[EG_RESOURCE_ADC-1]=1,[EG_RESOURCE_PWM-1]=2}};
    eg_resources_init(&r,&policy);
    eg_capabilities_t caps;assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS));
    const eg_peripheral_provider_t providers[]={EG_ADC_NATIVE_PROVIDER,EG_PWM_NATIVE_PROVIDER,EG_PULSE_NATIVE_PROVIDER};
    eg_peripherals_t m={0};assert(!eg_peripherals_init(&m,providers,3,&caps,NULL));
    assert(eg_peripherals_count(&m)==3);
    const eg_battery_provider_t *battery=eg_battery_adc_provider(&r,11);
    const eg_backlight_provider_t *lamp=eg_backlight_pwm_provider(&r,15);
    assert(battery && lamp && !r.count && !adc_creates && !ledc_calls);
    eg_adc_native_t a={.resources=&r};eg_pwm_native_t p={.resources=&r};eg_pulse_native_t c={.resources=&r};
    eg_peripheral_session_t as={0},ps={0},cs={0};
    eg_peripheral_reading_t reading;
    assert(!eg_peripheral_open(&m,&as,"analog",16,&a)&&r.count==1&&!adc_creates);
    eg_battery_sample_t b={0};assert(!battery->read(battery->context,&b)&&b.millivolts==3700);
    assert(eg_peripheral_read(&as,EG_MEASURE_VOLTAGE_MV,0,&reading)==ESP_ERR_INVALID_STATE&&!reading.valid&&adc_creates==1);
    assert(!battery->cleanup(battery->context)&&r.count==1);
    assert(!eg_peripheral_read(&as,EG_MEASURE_VOLTAGE_MV,1,&reading)&&reading.valid&&reading.value==1850&&adc_reads==8&&r.count==1);
    assert(!battery->read(battery->context,&b)&&!battery->cleanup(battery->context));
    adc_fault=2;assert(eg_peripheral_read(&as,EG_MEASURE_VOLTAGE_MV,2,&reading)==ESP_FAIL&&!reading.valid&&!adc_live&&r.count==1);
    adc_fault=0;
    assert(!lamp->start(lamp->context)&&!lamp->set(lamp->context,25)&&timers[0]);unsigned lampd=duty[0];
    const eg_resource_key_t slot={EG_RESOURCE_PWM,1};
    assert(eg_resources_claim(&r,17,&slot,1));unsigned call=ledc_calls;
    assert(eg_peripheral_open(&m,&ps,"output",17,&p)==ESP_ERR_INVALID_STATE&&ledc_calls==call);
    assert(eg_resources_release(&r,17,&slot,1));
    ledc_fault=1;
    assert(eg_peripheral_open(&m,&ps,"output",17,&p)==ESP_FAIL&&!timers[1]&&timers[0]);
    ledc_fault=0;
    assert(!eg_peripheral_open(&m,&ps,"output",17,&p)&&timers[1]&&freq[1]==1000&&duty[1]==1024);
    assert(!eg_pwm_native_set(&p,500)&&duty[1]==512&&duty[0]==lampd&&freq[0]==5000);
    assert(eg_pwm_native_set(&p,1001)==ESP_ERR_INVALID_ARG);
    assert(!eg_peripheral_close(&ps)&&timers[0]&&!timers[1]);
    assert(!lamp->set(lamp->context,75)&&!lamp->stop(lamp->context)&&!timers[0]);
    pcnt_fault=1;assert(eg_peripheral_open(&m,&cs,"pulse",18,&c)==ESP_FAIL&&!pcnt_alloc);pcnt_fault=0;
    assert(!eg_peripheral_open(&m,&cs,"pulse",18,&c)&&pcnt_enabled&&!pcnt_running);
    assert(!eg_peripheral_read(&cs,EG_MEASURE_FREQUENCY_HZ,100,&reading)&&!reading.valid&&reading.next_due_us==100100);
    assert(!eg_peripheral_read(&cs,EG_MEASURE_FREQUENCY_HZ,100000,&reading)&&pcnt_starts==1&&!reading.valid);
    assert(eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,100000,&reading)==ESP_ERR_INVALID_ARG);
    assert(!eg_peripheral_read(&cs,EG_MEASURE_FREQUENCY_HZ,100100,&reading)&&reading.value==1230&&reading.valid);
    pulse_count=0;assert(!eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,200000,&reading)&&!reading.valid);
    assert(!eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,300000,&reading)&&reading.valid&&!reading.value);
    assert(!eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,400000,&reading));
    assert(eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,2500001,&reading)==ESP_ERR_INVALID_RESPONSE&&!pcnt_running);
    assert(!eg_peripheral_close(&cs)&&!pcnt_alloc);
    /* Cleanup fault reserves controller/pin and rejects the battery without SDK access. */
    adc_fault=3;assert(eg_peripheral_read(&as,EG_MEASURE_VOLTAGE_MV,3,&reading)==ESP_FAIL&&!reading.valid);
    unsigned creates=adc_creates;assert(battery->read(battery->context,&b)==ESP_ERR_INVALID_STATE&&adc_creates==creates);
    assert(!battery->cleanup(battery->context));
    assert(eg_peripheral_close(&as)==ESP_FAIL&&eg_peripherals_availability(&m,"analog")==EG_PERIPHERAL_QUARANTINED);
    assert(eg_peripheral_close(&as)==ESP_FAIL&&cal_live&&adc_live);
    assert(eg_resources_owner(&r,(eg_resource_key_t){EG_RESOURCE_ADC,0})==16);
    assert(!eg_peripheral_open(&m,&cs,"pulse",18,&c));
    assert(!eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,3000000,&reading));
    pcnt_fault=2;unsigned stops=pcnt_stops;
    assert(eg_peripheral_read(&cs,EG_MEASURE_PULSE_COUNT,3100000,&reading)==ESP_FAIL);
    assert(eg_peripheral_close(&cs)==ESP_FAIL&&pcnt_stops==stops+1);
    assert(eg_peripheral_close(&cs)==ESP_FAIL&&pcnt_stops==stops+1);
    assert(!eg_peripherals_quiescent(&m));
    return 0;
}
