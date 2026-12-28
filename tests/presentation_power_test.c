#include <assert.h>
#include <string.h>
#include "eg_presentation.h"
#include "eg_backlight_pwm.h"
#include "eg_board.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#ifdef CONFIG_IDF_TARGET_ESP32S3
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,.capabilities=EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_SPI|EG_CAP_WIFI};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned gpio){return gpio<55;}
static eg_presentation_t m;
static eg_display_t display;
static eg_touch_t touch;
static eg_power_t power;
static eg_resources_t resources;
static eg_capabilities_t caps;
static uint64_t now=1000000;
static bool timer,paused,channel,gpio;
static unsigned physical,duty_value,sequence,display_stopped,touch_stopped,lamp_stopped;
static bool fail_display,fail_touch_stop,fail_lamp_stop,fail_set,fail_channel,fail_write,fail_read;
static unsigned writes,commits;
static bool exists,mounted,opened,write_open,fail_commit;
static uint8_t wire[8],staged[8];
uint64_t eg_system_uptime_us(void) {return now;}
esp_err_t gpio_config(const gpio_config_t *c)
{
    assert(c->pin_bit_mask==(UINT64_C(1)<<7)); gpio=c->mode==GPIO_MODE_OUTPUT; return ESP_OK;
}
esp_err_t gpio_set_level(gpio_num_t pin,uint32_t level)
{assert(pin==7&&!gpio);physical=level;return ESP_OK;}
esp_err_t gpio_set_direction(gpio_num_t pin,gpio_mode_t mode)
{assert(pin==7&&mode==GPIO_MODE_OUTPUT);gpio=true;return ESP_OK;}
esp_err_t ledc_timer_config(const ledc_timer_config_t *c)
{
    assert(c->speed_mode==LEDC_LOW_SPEED_MODE&&c->timer_num==LEDC_TIMER_0);
    if(c->deconfigure){assert(timer&&paused&&!channel);timer=false;paused=false;}
    else {assert(!timer&&gpio&&c->freq_hz==5000&&c->duty_resolution==LEDC_TIMER_10_BIT);timer=true;}
    return ESP_OK;
}
esp_err_t ledc_channel_config(const ledc_channel_config_t *c)
{
    assert(timer&&gpio&&c->gpio_num==7&&!channel);channel=true;duty_value=c->duty;
    assert(duty_value==physical*1024);
    return fail_channel?ESP_FAIL:ESP_OK;
}
esp_err_t ledc_timer_pause(int mode,int index)
{assert(mode==LEDC_LOW_SPEED_MODE&&index==LEDC_TIMER_0&&timer&&!channel);paused=true;return ESP_OK;}
esp_err_t ledc_set_duty(int mode,int index,uint32_t d)
{assert(mode==LEDC_LOW_SPEED_MODE&&index==LEDC_CHANNEL_0&&channel&&d<=1024);duty_value=d;return fail_set?ESP_FAIL:ESP_OK;}
esp_err_t ledc_update_duty(int mode,int index)
{assert(mode==LEDC_LOW_SPEED_MODE&&index==LEDC_CHANNEL_0&&channel);return ESP_OK;}
esp_err_t ledc_stop(int mode,int index,uint32_t level)
{
    assert(mode==LEDC_LOW_SPEED_MODE&&index==LEDC_CHANNEL_0&&channel&&level==physical);
    lamp_stopped=++sequence;
    if(fail_lamp_stop)return ESP_FAIL;
    channel=false;return ESP_OK;
}
static esp_err_t dstart(void *ctx)
{(void)ctx;assert(channel&&power.no_sleep_owners&&duty_value==physical*1024);return fail_display?ESP_FAIL:ESP_OK;}
static esp_err_t dstop(void *ctx)
{(void)ctx;display_stopped=++sequence;return ESP_OK;}
static esp_err_t dwrite(void *ctx,const eg_display_region_t *r,const void *p,size_t n)
{(void)ctx;(void)r;(void)p;(void)n;return fail_write?ESP_FAIL:ESP_OK;}
static esp_err_t tstart(void *ctx){(void)ctx;assert(display.state==EG_DISPLAY_ACTIVE);return ESP_OK;}
static esp_err_t tstop(void *ctx){(void)ctx;touch_stopped=++sequence;return fail_touch_stop?ESP_FAIL:ESP_OK;}
static esp_err_t tread(void *ctx,eg_touch_sample_t *s){(void)ctx;*s=(eg_touch_sample_t){0};return fail_read?ESP_FAIL:ESP_OK;}
static const eg_display_provider_t dp={.start=dstart,.stop=dstop,.write=dwrite,.info={800,480,EG_DISPLAY_RGB565}};
static const eg_touch_provider_t tp={.start=tstart,.stop=tstop,.read=tread,.width=800,.height=480};
esp_err_t nvs_flash_init_partition(const char *p)
{assert(!mounted&&!strcmp(p,"eg_config"));mounted=true;return ESP_OK;}
esp_err_t nvs_flash_deinit_partition(const char *p)
{assert(mounted&&!opened&&!strcmp(p,"eg_config"));mounted=false;return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,nvs_open_mode_t mode,nvs_handle_t *h)
{assert(mounted&&!opened&&!strcmp(p,"eg_config")&&!strcmp(ns,"core"));opened=true;write_open=mode==NVS_READWRITE;*h=1;return ESP_OK;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *v,size_t *n)
{assert(h==1&&opened&&!write_open&&!strcmp(key,"presentation")&&*n==8);if(!exists)return ESP_ERR_NVS_NOT_FOUND;memcpy(v,wire,8);return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *v,size_t n)
{assert(h==1&&opened&&write_open&&!strcmp(key,"presentation")&&n==8);memcpy(staged,v,8);++writes;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h)
{assert(h==1&&opened&&write_open);++commits;if(fail_commit)return ESP_FAIL;memcpy(wire,staged,8);exists=true;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1&&opened);opened=false;}
static void settings_test(void)
{
    eg_presentation_config_state_t s;
    eg_config_state_t core={.value=eg_config_defaults(),.status=EG_CONFIG_DEFAULTS};
    eg_presentation_config_load(&s);assert(s.status==EG_CONFIG_DEFAULTS&&s.value.brightness==100&&!s.value.timeout_seconds);
    assert(eg_presentation_config_save(&s,&core,s.value)==EG_SAVE_UNCHANGED&&!writes);
    assert(eg_presentation_config_save(&s,&core,(eg_presentation_config_t){4,10})==EG_SAVE_INVALID);
    assert(eg_presentation_config_save(&s,&core,(eg_presentation_config_t){60,25})==EG_SAVE_OK);
    assert(writes==1&&commits==1&&exists);
    eg_presentation_config_load(&s);assert(s.status==EG_CONFIG_LOADED&&s.value.brightness==25&&s.value.timeout_seconds==60);
    wire[2]=2;eg_presentation_config_load(&s);assert(s.status==EG_CONFIG_UNSUPPORTED&&s.value.brightness==100);
    assert(eg_presentation_config_save(&s,&core,(eg_presentation_config_t){60,30})==EG_SAVE_BLOCKED&&writes==1);
    wire[2]=1;wire[7]=1;eg_presentation_config_load(&s);assert(s.status==EG_CONFIG_INVALID);
    wire[7]=0;eg_presentation_config_load(&s);
    core.status=EG_CONFIG_INVALID;
    assert(eg_presentation_config_save(&s,&core,(eg_presentation_config_t){60,30})==EG_SAVE_BLOCKED&&writes==1);
    core.status=EG_CONFIG_DEFAULTS;fail_commit=true;
    assert(eg_presentation_config_save(&s,&core,(eg_presentation_config_t){60,30})==EG_SAVE_IO);
    assert(s.status==EG_CONFIG_UNAVAILABLE&&s.value.brightness==25&&!mounted&&!opened);
}
int main(void)
{
    settings_test();
    eg_resource_policy_t policy={.gpio=UINT64_C(1)<<7};
    eg_resources_init(&resources,&policy);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_DISPLAY|EG_CAP_TOUCH|EG_CAP_POWER));
    assert(!eg_display_init(&display,&dp,&caps,NULL));assert(!eg_touch_init(&touch,&tp,&caps,NULL));
    assert(!eg_power_init(&power,&caps,NULL));
    const eg_backlight_provider_t *lamp=eg_backlight_pwm_provider(&resources,15);assert(lamp);
    assert(!eg_presentation_init(&m,&display,&touch,&power,15,lamp,(eg_presentation_config_t){5,25}));
    assert(eg_presentation_sleep_quiescent(&m)&&!resources.count&&!timer);
    assert(eg_presentation_reveal(&m)==ESP_ERR_INVALID_STATE);
    /* Failed channel setup unwinds all hardware and releases hold. */
    fail_channel=true;assert(eg_presentation_resume(&m)==ESP_FAIL);fail_channel=false;
    assert(eg_presentation_sleep_quiescent(&m)&&!resources.count&&!timer&&!gpio);
    fail_display=true;assert(eg_presentation_resume(&m)==ESP_FAIL);fail_display=false;
    assert(eg_presentation_sleep_quiescent(&m)&&!resources.count&&!timer);
    assert(!eg_presentation_resume(&m)&&m.state==EG_PRESENTATION_DARK&&resources.count==1);
    assert(!eg_presentation_sleep_quiescent(&m)&&!eg_presentation_reveal(&m));
    assert(duty_value==(physical?768u:256u));
    assert(!eg_presentation_configure(&m,(eg_presentation_config_t){5,0}));
    assert(duty_value==physical*1024);
    assert(!eg_presentation_configure(&m,(eg_presentation_config_t){5,100}));
    assert(duty_value==(physical?0u:1024u));
    now+=6000000;assert(!eg_presentation_idle_step(&m,true)&&m.state==EG_PRESENTATION_VISIBLE);
    assert(!eg_power_set_saving(&power,true));now+=6000000;
    assert(!eg_presentation_idle_step(&m,false)&&m.state==EG_PRESENTATION_VISIBLE);
    touch.valid=true;touch.sample.pressed=true;
    assert(!eg_presentation_idle_step(&m,true)&&m.state==EG_PRESENTATION_VISIBLE);
    touch.sample.pressed=false;
    assert(!eg_power_request(&power,1,EG_POWER_REQUIRE_PERFORMANCE));now+=6000000;
    assert(!eg_presentation_idle_step(&m,true)&&m.state==EG_PRESENTATION_VISIBLE);
    assert(!eg_power_release(&power,1,EG_POWER_REQUIRE_PERFORMANCE));now+=6000000;
    assert(!eg_presentation_idle_step(&m,true)&&eg_presentation_sleep_quiescent(&m));
    assert(lamp_stopped<touch_stopped&&touch_stopped<display_stopped&&!resources.count&&!power.no_sleep_owners);
    /* Fault after a successful start: read-only status must reflect the peer,
     * and idle/shutdown must not silently retry its failed operation. */
    assert(!eg_presentation_resume(&m)&&!eg_presentation_reveal(&m));
    fail_write=true;
    eg_display_region_t region={0,0,1,1};uint16_t pixel=0;
    assert(eg_display_write(&display,&region,&pixel,sizeof(pixel))==ESP_FAIL);
    eg_presentation_status_t status;
    assert(!eg_presentation_status(&m,&status)&&status.state==EG_PRESENTATION_FAULT&&status.error==ESP_FAIL&&status.sleep_blocked);
    assert(m.state==EG_PRESENTATION_VISIBLE); /* snapshot is read-only */
    unsigned before=sequence;
    assert(eg_presentation_idle_step(&m,true)==ESP_FAIL&&m.state==EG_PRESENTATION_FAULT&&sequence==before);
    assert(eg_presentation_shutdown(&m)==ESP_ERR_INVALID_STATE&&sequence==before);
    fail_write=false;assert(!eg_presentation_suspend(&m)&&eg_presentation_sleep_quiescent(&m));
    assert(!eg_presentation_resume(&m));
    fail_read=true;assert(eg_touch_poll(&touch)==ESP_FAIL);
    assert(!eg_presentation_status(&m,&status)&&status.state==EG_PRESENTATION_FAULT&&!status.redraw_required);
    assert(eg_presentation_reveal(&m)==ESP_FAIL&&m.state==EG_PRESENTATION_FAULT);
    fail_read=false;assert(!eg_presentation_suspend(&m));
    /* A separately dispatching peer cannot allow partial startup or lamp changes. */
    eg_event_bus_t peer={0};display.events=&peer;peer.dispatching=true;
    assert(eg_presentation_resume(&m)==ESP_ERR_INVALID_STATE&&!resources.count);
    peer.dispatching=false;assert(!eg_presentation_resume(&m));
    peer.dispatching=true;assert(eg_presentation_reveal(&m)==ESP_ERR_INVALID_STATE&&m.state==EG_PRESENTATION_DARK);
    peer.dispatching=false;display.events=NULL;
    display.busy=true;assert(eg_presentation_suspend(&m)==ESP_ERR_INVALID_STATE&&resources.count==1);
    display.busy=false;touch.busy=true;
    assert(eg_presentation_reveal(&m)==ESP_ERR_INVALID_STATE&&m.state==EG_PRESENTATION_DARK);
    touch.busy=false;assert(!eg_presentation_reveal(&m));
    assert(!eg_power_release(&power,15,EG_POWER_REQUIRE_NO_SLEEP));
    assert(!eg_presentation_status(&m,&status)&&status.state==EG_PRESENTATION_FAULT);
    assert(eg_presentation_configure(&m,m.settings)==ESP_ERR_INVALID_STATE);
    assert(!eg_presentation_suspend(&m));
    assert(!eg_power_request(&power,15,EG_POWER_REQUIRE_NO_SLEEP));
    assert(!eg_presentation_sleep_quiescent(&m)&&eg_presentation_resume(&m)==ESP_ERR_INVALID_STATE);
    assert(!eg_power_release(&power,15,EG_POWER_REQUIRE_NO_SLEEP));
    assert(!eg_presentation_resume(&m)&&!eg_presentation_reveal(&m));
    fail_set=true;assert(eg_presentation_configure(&m,(eg_presentation_config_t){5,50})==ESP_FAIL);
    fail_set=false;assert(m.state==EG_PRESENTATION_FAULT&&m.settings.brightness==100&&!eg_presentation_sleep_quiescent(&m));
    fail_touch_stop=true;assert(eg_presentation_suspend(&m)==ESP_FAIL);
    assert(m.held&&!eg_presentation_sleep_quiescent(&m)&&!resources.count);
    assert(eg_presentation_shutdown(&m)==ESP_ERR_INVALID_STATE);
    fail_touch_stop=false;assert(!eg_presentation_suspend(&m)&&eg_presentation_sleep_quiescent(&m));
    assert(!eg_presentation_resume(&m));
    fail_lamp_stop=true;
    assert(eg_presentation_suspend(&m)==ESP_FAIL&&m.held&&resources.count==1&&m.lamp_open);
    assert(!eg_presentation_sleep_quiescent(&m)&&eg_presentation_resume(&m)==ESP_ERR_INVALID_STATE);
    assert(eg_presentation_shutdown(&m)==ESP_ERR_INVALID_STATE);
    return 0;
}
