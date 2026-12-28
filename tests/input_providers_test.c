#include "eg_buttons.h"
#include "eg_rotary.h"
#include "eg_gestures.h"
#include "eg_platform.h"
#include "driver/gpio.h"
#include "sdkconfig.h"
#include <assert.h>

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_WIFI|EG_CAP_GPIO|EG_CAP_I2C};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned gpio){return gpio<55;}
static eg_resources_t resources;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_input_t input;
static eg_buttons_t buttons;
static eg_rotary_t rotary;
static eg_touch_t touch;
static eg_gestures_t gesture;
static unsigned calls,reads;
static int level[9]={0,0,0,1,1,1,1,0,0};
static bool configured[9];
static int fail_pin=-1,fail_disable=-1;
esp_err_t gpio_config(const gpio_config_t *c){
    unsigned pin=0;while(pin<9 && c->pin_bit_mask!=(UINT64_C(1)<<pin))pin++;
    assert(pin>=3 && pin<=8 && eg_resources_owner(&resources,(eg_resource_key_t){EG_RESOURCE_GPIO,pin})==1);
    assert(c->intr_type==GPIO_INTR_DISABLE);
    calls++;
    if((c->mode==GPIO_MODE_INPUT && (int)pin==fail_pin) ||
       (c->mode==GPIO_MODE_DISABLE && (int)pin==fail_disable))return ESP_FAIL;
    configured[pin]=c->mode==GPIO_MODE_INPUT;
    assert(c->mode!=GPIO_MODE_INPUT || c->pull_up_en==GPIO_PULLUP_ENABLE);
    return ESP_OK;
}
esp_err_t gpio_set_level(gpio_num_t p,uint32_t v){(void)p;(void)v;assert(false);return ESP_FAIL;}
esp_err_t gpio_set_direction(gpio_num_t p,gpio_mode_t d){(void)p;(void)d;assert(false);return ESP_FAIL;}
int gpio_get_level(gpio_num_t p){assert(p>=3 && p<=8 && configured[p]);reads++;return level[p];}
static eg_touch_sample_t next;
static bool touch_fail;
static esp_err_t touch_start(void *p){(void)p;return ESP_OK;}
static esp_err_t touch_stop(void *p){(void)p;return ESP_OK;}
static esp_err_t touch_read(void *p,eg_touch_sample_t *s){(void)p;if(touch_fail)return ESP_FAIL;*s=next;return ESP_OK;}
static const eg_touch_provider_t provider={touch_start,touch_stop,touch_read,NULL,800,480};
static eg_input_event_t take(uint8_t kind,int16_t value){
    eg_input_event_t e;assert(!eg_input_take(&input,&e) && e.kind==kind && e.value==value);return e;
}
static void empty(void){eg_input_event_t e;assert(eg_input_take(&input,&e)==ESP_ERR_NOT_FOUND);}
static void fill(unsigned n){
    eg_input_event_t e={.source=EG_INPUT_VIRTUAL,.kind=EG_INPUT_PRESS,.value=99};
    for(unsigned k=0;k<n;k++)assert(!eg_input_submit(&input,&e));
}
static void drain(unsigned n){while(n--)take(EG_INPUT_PRESS,99);}
static void test_buttons(void){
    assert(!eg_buttons_init(&buttons,&input,&resources,1)&&!calls);
    eg_resource_key_t key={EG_RESOURCE_GPIO,4};
    assert(eg_resources_claim(&resources,1,&key,1)); /* same-owner collision */
    assert(eg_buttons_start(&buttons)==ESP_ERR_INVALID_STATE && resources.count==1 && !configured[3] && !calls);
    assert(eg_resources_release(&resources,1,&key,1));
    fail_pin=5;assert(eg_buttons_start(&buttons)==ESP_FAIL && !resources.count);fail_pin=-1;
    assert(!eg_buttons_start(&buttons)&&resources.count==4);
    uint32_t start=UINT32_MAX-10;
    assert(!eg_buttons_poll(&buttons,start));
    level[3]=0;assert(!eg_buttons_poll(&buttons,start+1));
    level[3]=1;assert(!eg_buttons_poll(&buttons,start+5));
    level[3]=0;assert(!eg_buttons_poll(&buttons,start+8));
    assert(!eg_buttons_poll(&buttons,start+27));empty();
    assert(!eg_buttons_poll(&buttons,start+28));take(EG_INPUT_PRESS,1);
    assert(!eg_buttons_poll(&buttons,start+627));empty();
    assert(!eg_buttons_poll(&buttons,start+628));take(EG_INPUT_LONG_PRESS,1);
    assert(!eg_buttons_poll(&buttons,start+1000));empty();
    level[3]=1;assert(!eg_buttons_poll(&buttons,start+1001));
    fill(8);assert(eg_buttons_poll(&buttons,start+1021)==ESP_ERR_NO_MEM);
    unsigned prior=reads;
    assert(eg_buttons_poll(&buttons,start+1022)==ESP_ERR_NO_MEM && prior==reads);
    drain(1);assert(!eg_buttons_poll(&buttons,start+1023));
    drain(7);take(EG_INPUT_RELEASE,1);empty();
    assert(eg_buttons_poll(&buttons,start+1022)==ESP_ERR_INVALID_ARG);
    level[4]=0;assert(!eg_buttons_poll(&buttons,start+1024));
    assert(!eg_buttons_poll(&buttons,start+1044));take(EG_INPUT_PRESS,2);
    fill(8);assert(eg_buttons_stop(&buttons)==ESP_ERR_NO_MEM && resources.count==4);
    drain(8);assert(!eg_buttons_stop(&buttons)&&!resources.count);take(EG_INPUT_RELEASE,2);
    level[4]=1;assert(!eg_buttons_start(&buttons));
    events.dispatching=true;prior=reads;
    assert(eg_buttons_poll(&buttons,1)==ESP_ERR_INVALID_STATE && reads==prior);
    events.dispatching=false;
    assert(!eg_buttons_shutdown(&buttons)&&!resources.count);
}
static void phase(unsigned s){level[7]=(s>>1)&1;level[8]=s&1;}
static void step(unsigned s){phase(s);assert(!eg_rotary_poll(&rotary));}
static void test_rotary(void){
    assert(!eg_rotary_init(&rotary,&input,&resources,1));
    eg_resource_key_t key={EG_RESOURCE_GPIO,8};
    assert(eg_resources_claim(&resources,1,&key,1));
    assert(eg_rotary_start(&rotary)==ESP_ERR_INVALID_STATE && resources.count==1 && !configured[7]);
    assert(eg_resources_release(&resources,1,&key,1));
    phase(0);assert(!eg_rotary_start(&rotary)&&resources.count==2);
    step(1);step(0);empty(); /* bounce reverses partial movement */
    step(1);step(3);step(2);step(0);take(EG_INPUT_ROTATE,1);
    step(2);step(3);step(1);step(0);take(EG_INPUT_ROTATE,-1);
    step(1);step(2);step(0);empty(); /* illegal transition clears partial */
    step(2);step(3);step(1);empty(); /* reverses prior +1 then two -1 */
    step(0);empty();
    step(2);take(EG_INPUT_ROTATE,-1);
    /* Reset partial state and start from a known phase. */
    assert(!eg_rotary_stop(&rotary)&&!resources.count);
    phase(0);assert(!eg_rotary_start(&rotary));
    fill(8);step(1);step(3);step(2);phase(0);
    assert(eg_rotary_poll(&rotary)==ESP_ERR_NO_MEM);
    unsigned prior=reads;
    assert(eg_rotary_poll(&rotary)==ESP_ERR_NO_MEM && reads==prior);
    drain(8);assert(!eg_rotary_stop(&rotary)&&!resources.count);take(EG_INPUT_ROTATE,1);
    eg_board_encoder_t alternate=*rotary.binding;
    const eg_board_encoder_t *original=rotary.binding;
    alternate.transitions=2;alternate.invert=true;rotary.binding=&alternate;
    phase(0);assert(!eg_rotary_start(&rotary));
    step(1);step(3);take(EG_INPUT_ROTATE,-1);
    step(1);step(0);take(EG_INPUT_ROTATE,1);
    assert(!eg_rotary_stop(&rotary));rotary.binding=original;
}
static void poll(uint32_t t,bool pressed,uint16_t x,uint16_t y){
    next=(eg_touch_sample_t){x,y,pressed};assert(!eg_gestures_poll(&gesture,t));
}
static void test_gestures(void){
    assert(!eg_touch_init(&touch,&provider,&caps,&events) && !eg_touch_start(&touch));
    assert(!eg_gestures_init(&gesture,&input,&touch));
    poll(0,true,50,50);take(EG_INPUT_TOUCH_DOWN,0);
    poll(100,false,0,0);eg_input_event_t up=take(EG_INPUT_TOUCH_UP,0);
    assert(up.x==50 && up.y==50);take(EG_INPUT_TAP,0);empty();
    poll(200,true,400,200);take(EG_INPUT_TOUCH_DOWN,0);
    poll(300,true,470,200);poll(400,true,550,200);
    assert(take(EG_INPUT_TOUCH_MOVE,0).x==550);
    poll(500,false,0,0);take(EG_INPUT_TOUCH_UP,0);take(EG_INPUT_SWIPE_RIGHT,0);
    poll(600,true,400,200);take(EG_INPUT_TOUCH_DOWN,0);
    poll(700,true,300,200);poll(800,true,400,200);take(EG_INPUT_TOUCH_MOVE,0);
    poll(900,false,0,0);take(EG_INPUT_TOUCH_UP,0);empty(); /* out-and-back not tap */
    poll(1000,true,100,100);take(EG_INPUT_TOUCH_DOWN,0);
    poll(1200,true,100,100);poll(1400,true,100,100);poll(1600,true,100,100);
    poll(1700,false,0,0);take(EG_INPUT_TOUCH_UP,0);take(EG_INPUT_TOUCH_HOLD,0);
    poll(1800,true,100,100);take(EG_INPUT_TOUCH_DOWN,0);
    fill(7);next=(eg_touch_sample_t){0};
    assert(eg_gestures_poll(&gesture,1900)==ESP_ERR_NO_MEM && input.count==7);
    drain(1);assert(!eg_gestures_poll(&gesture,1901)&&input.count==8);
    drain(6);take(EG_INPUT_TOUCH_UP,0);take(EG_INPUT_TAP,0);empty();
    poll(2000,true,120,130);take(EG_INPUT_TOUCH_DOWN,0);
    fill(8);touch_fail=true;assert(eg_gestures_poll(&gesture,2001)==ESP_ERR_NO_MEM);
    drain(8);assert(eg_gestures_poll(&gesture,2002)==ESP_ERR_INVALID_STATE);
    assert(take(EG_INPUT_TOUCH_CANCEL,0).x==120);empty();touch_fail=false;
    assert(!eg_touch_stop(&touch)&&!eg_touch_start(&touch));
    poll(2100,true,200,200);take(EG_INPUT_TOUCH_DOWN,0);
    poll(2700,false,0,0);take(EG_INPUT_TOUCH_UP,0);empty(); /* delayed sampling is ambiguous */
    fill(8);next=(eg_touch_sample_t){200,200,true};
    assert(eg_gestures_poll(&gesture,2800)==ESP_ERR_NO_MEM);drain(8);
    poll(2801,true,200,200);take(EG_INPUT_TOUCH_DOWN,0);
    poll(2900,false,0,0);take(EG_INPUT_TOUCH_UP,0);empty(); /* pending DOWN delayed recognition */
    poll(3000,true,200,200);take(EG_INPUT_TOUCH_DOWN,0);
    fill(8);assert(eg_gestures_cancel(&gesture)==ESP_ERR_NO_MEM);
    drain(8);assert(!eg_gestures_cancel(&gesture));take(EG_INPUT_TOUCH_CANCEL,0);
    /* Explicit cancellation resets epoch even after >2^31 ms standby. */
    poll(UINT32_C(0xf0000000),true,100,100);take(EG_INPUT_TOUCH_DOWN,0);
    poll(UINT32_C(0xf0000064),false,0,0);take(EG_INPUT_TOUCH_UP,0);take(EG_INPUT_TAP,0);
    assert(!eg_gestures_cancel(&gesture));poll(5,false,0,0);empty();
    assert(!eg_gestures_shutdown(&gesture)&&!eg_touch_shutdown(&touch));
}
int main(void){
    eg_resource_policy_t policy={.gpio=UINT64_C(0x1f8)};
    eg_resources_init(&resources,&policy);eg_events_init(&events);
    assert(eg_capabilities_init(&caps,EG_CAP_GPIO,EG_CAP_GPIO,EG_CAP_INPUT|EG_CAP_TOUCH));
    assert(!eg_input_init(&input,&caps,&events));
    test_buttons();test_rotary();test_gestures();
    /* Cleanup failure is quarantined, while other GPIO handles close. */
    assert(!eg_buttons_start(&buttons));fail_disable=5;
    assert(eg_buttons_shutdown(&buttons)==ESP_FAIL && resources.count==1 && configured[5]);
    assert(eg_buttons_shutdown(&buttons)==ESP_FAIL && resources.count==1);
    assert(!eg_input_shutdown(&input));
    return 0;
}
