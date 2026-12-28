#include <assert.h>
#include <stdint.h>
#include "eg_display.h"
#include "eg_touch.h"
#include "eg_input.h"
#include "eg_lifecycle.h"

static eg_display_t display;
static eg_touch_t touch;
static eg_input_t input;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static unsigned starts, stops, writes, reads;
static esp_err_t start_error, stop_error, io_error;
static eg_touch_sample_t next_touch;
static eg_display_region_t last_region;
static size_t last_size;
static unsigned token;

static esp_err_t display_start(void *context)
{
    assert(context==&token); ++starts;
    assert(eg_display_stop(&display)==ESP_ERR_INVALID_STATE);
    assert(eg_display_shutdown(&display)==ESP_ERR_INVALID_STATE);
    return start_error;
}
static esp_err_t display_stop(void *context)
{
    assert(context==&token); ++stops;
    assert(!(caps.ready&EG_CAP_DISPLAY));
    assert(eg_display_start(&display)==ESP_ERR_INVALID_STATE);
    return stop_error;
}
static esp_err_t display_write(void *context,const eg_display_region_t *r,
                              const void *pixels,size_t bytes)
{
    assert(context==&token && pixels); ++writes;
    assert(eg_display_stop(&display)==ESP_ERR_INVALID_STATE);
    last_region=*r; last_size=bytes;
    return io_error;
}
static esp_err_t touch_start(void *context)
{
    assert(context==&token); ++starts;
    assert(eg_touch_stop(&touch)==ESP_ERR_INVALID_STATE);
    return start_error;
}
static esp_err_t touch_stop(void *context)
{
    assert(context==&token); ++stops;
    assert(!(caps.ready&EG_CAP_TOUCH));
    assert(eg_touch_start(&touch)==ESP_ERR_INVALID_STATE);
    return stop_error;
}
static esp_err_t touch_read(void *context,eg_touch_sample_t *out)
{
    assert(context==&token); ++reads;
    assert(eg_touch_shutdown(&touch)==ESP_ERR_INVALID_STATE);
    *out=next_touch;
    return io_error;
}

static void test_display(void)
{
    eg_display_provider_t p={display_start,display_stop,display_write,&token,{800,480,EG_DISPLAY_RGB565}};
    eg_display_t absent={0};
    eg_display_status_t s;
    assert(!eg_display_init(&absent,NULL,&caps,&events));
    assert(eg_display_start(&absent)==ESP_ERR_NOT_SUPPORTED);
    assert(!eg_display_status(&absent,&s)&&!s.available&&!s.busy);
    assert(!eg_display_shutdown(&absent));
    p.info.width=0;
    assert(eg_display_init(&display,&p,&caps,&events)==ESP_ERR_INVALID_ARG);
    p.info.width=800;
    assert(!eg_display_init(&display,&p,&caps,&events));
    assert(!starts&&!stops&&!(caps.ready&EG_CAP_DISPLAY));
    assert(!eg_display_status(&display,&s)&&s.available&&s.info.width==800&&s.info.height==480);
    assert(eg_display_init(&display,&p,&caps,&events)==ESP_ERR_INVALID_STATE);
    start_error=ESP_FAIL;
    stop_error=ESP_FAIL;
    assert(eg_display_start(&display)==ESP_FAIL && starts==1 && stops==1);
    assert(!eg_display_status(&display,&s)&&s.state==EG_DISPLAY_FAULT&&s.cleanup_error==ESP_FAIL);
    assert(eg_display_start(&display)==ESP_ERR_INVALID_STATE);
    assert(eg_display_shutdown(&display)==ESP_ERR_INVALID_STATE && stops==1);
    start_error=stop_error=ESP_OK;
    assert(!eg_display_stop(&display)&&stops==2);
    assert(!eg_display_start(&display)&&caps.ready&EG_CAP_DISPLAY);
    uint8_t pixels[6400]={0};
    eg_display_region_t r={0,476,800,4};
    assert(!eg_display_write(&display,&r,pixels,sizeof(pixels)));
    assert(last_region.width==800&&last_region.y==476&&last_size==6400&&writes==1);
    assert(eg_display_write(&display,&r,pixels,sizeof(pixels)-1)==ESP_ERR_INVALID_SIZE);
    r.y=477;
    assert(eg_display_write(&display,&r,pixels,sizeof(pixels))==ESP_ERR_INVALID_ARG);
    r=(eg_display_region_t){UINT16_MAX,0,2,1};
    assert(eg_display_write(&display,&r,pixels,4)==ESP_ERR_INVALID_ARG);
    r=(eg_display_region_t){799,479,1,1};
    assert(!eg_display_write(&display,&r,pixels,2));
    events.dispatching=true;
    assert(eg_display_write(&display,&r,pixels,2)==ESP_ERR_INVALID_STATE);
    assert(eg_display_stop(&display)==ESP_ERR_INVALID_STATE && writes==2);
    assert(!eg_display_status(&display,&s)&&s.state==EG_DISPLAY_ACTIVE);
    events.dispatching=false;
    io_error=ESP_FAIL;
    assert(eg_display_write(&display,&r,pixels,2)==ESP_FAIL);
    assert(!(caps.ready&EG_CAP_DISPLAY));
    assert(eg_display_shutdown(&display)==ESP_ERR_INVALID_STATE);
    assert(!eg_display_stop(&display));
    io_error=ESP_OK;
    assert(!eg_display_shutdown(&display));
    assert(!eg_display_shutdown(&display));
    assert(eg_display_start(&display)==ESP_ERR_INVALID_STATE);
    assert(!eg_display_status(&display,&s)&&s.state==EG_DISPLAY_STOPPED&&!s.available);

    /* Independent format/geometry tests; no writes access the fake buffer. */
    display=(eg_display_t){0}; p.info=(eg_display_info_t){128,64,EG_DISPLAY_MONO1};
    assert(!eg_display_init(&display,&p,&caps,&events)&&!eg_display_start(&display));
    r=(eg_display_region_t){0,0,9,2};
    assert(!eg_display_write(&display,&r,pixels,4));
    assert(eg_display_write(&display,&r,pixels,3)==ESP_ERR_INVALID_SIZE);
    assert(!eg_display_shutdown(&display));
    display=(eg_display_t){0};p.info=(eg_display_info_t){65535,65535,EG_DISPLAY_RGB888};
    assert(!eg_display_init(&display,&p,&caps,&events)&&!eg_display_start(&display));
    r=(eg_display_region_t){0,0,65535,65535};
    assert(eg_display_write(&display,&r,pixels,1)==ESP_ERR_INVALID_SIZE);
    assert(!eg_display_shutdown(&display));
}

static void test_touch(void)
{
    eg_touch_provider_t p={touch_start,touch_stop,touch_read,&token,800,480};
    eg_touch_status_t s;
    eg_touch_t absent={0};
    assert(!eg_touch_init(&absent,NULL,&caps,&events));
    assert(eg_touch_start(&absent)==ESP_ERR_NOT_SUPPORTED);
    assert(!eg_touch_shutdown(&absent));
    p.height=0;
    assert(eg_touch_init(&touch,&p,&caps,&events)==ESP_ERR_INVALID_ARG);
    p.height=480;
    events.dispatching=true;
    assert(eg_touch_init(&touch,&p,&caps,&events)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(!eg_touch_init(&touch,&p,&caps,&events));
    assert(!eg_touch_status(&touch,&s)&&s.available&&!s.valid);
    start_error=stop_error=ESP_FAIL;
    assert(eg_touch_start(&touch)==ESP_FAIL);
    assert(!eg_touch_status(&touch,&s)&&s.state==EG_TOUCH_FAULT&&s.cleanup_error==ESP_FAIL);
    assert(eg_touch_shutdown(&touch)==ESP_ERR_INVALID_STATE);
    start_error=stop_error=ESP_OK;
    assert(!eg_touch_stop(&touch)&&!eg_touch_start(&touch));
    assert(caps.ready&EG_CAP_TOUCH);
    next_touch=(eg_touch_sample_t){799,479,true};
    assert(!eg_touch_poll(&touch)&&!eg_touch_status(&touch,&s));
    assert(s.valid&&s.sample.pressed&&s.sample.x==799&&s.sample.y==479);
    next_touch.pressed=false;
    assert(!eg_touch_poll(&touch)&&!eg_touch_status(&touch,&s));
    assert(s.valid&&!s.sample.pressed&&!s.sample.x&&!s.sample.y);
    events.dispatching=true;
    assert(eg_touch_poll(&touch)==ESP_ERR_INVALID_STATE);
    assert(!eg_touch_status(&touch,&s)&&s.valid);
    events.dispatching=false;
    next_touch=(eg_touch_sample_t){800,0,true};
    assert(eg_touch_poll(&touch)==ESP_ERR_INVALID_RESPONSE);
    assert(!eg_touch_status(&touch,&s)&&!s.valid&&s.state==EG_TOUCH_FAULT);
    assert(!(caps.ready&EG_CAP_TOUCH));
    assert(!eg_touch_stop(&touch)&&!eg_touch_start(&touch));
    io_error=ESP_FAIL;
    assert(eg_touch_poll(&touch)==ESP_FAIL);
    assert(eg_touch_shutdown(&touch)==ESP_ERR_INVALID_STATE);
    io_error=ESP_OK;
    assert(!eg_touch_stop(&touch)&&!eg_touch_shutdown(&touch));
}

static void test_input(void)
{
    eg_input_event_t e={.source=EG_INPUT_TOUCH,.kind=EG_INPUT_TOUCH_DOWN,.x=799,.y=479};
    eg_input_event_t out={.value=23};
    eg_input_status_t s;
    assert(!eg_input_init(&input,&caps,&events));
    assert(caps.ready==EG_CAP_INPUT);
    assert(eg_input_take(&input,&out)==ESP_ERR_NOT_FOUND&&out.value==23);
    assert(!eg_input_submit(&input,&e));
    e.kind=EG_INPUT_TOUCH_MOVE;
    for (unsigned i=0;i<100;i++) { e.x=(uint16_t)i; assert(!eg_input_submit(&input,&e)); }
    e.kind=EG_INPUT_TOUCH_UP;
    assert(!eg_input_submit(&input,&e));
    assert(events.count==0);
    assert(!eg_input_status(&input,&s)&&s.pending==3&&!s.rejected);
    assert(!eg_input_take(&input,&out)&&out.kind==EG_INPUT_TOUCH_DOWN&&out.x==799);
    assert(!eg_input_take(&input,&out)&&out.kind==EG_INPUT_TOUCH_MOVE&&out.x==99);
    assert(!eg_input_take(&input,&out)&&out.kind==EG_INPUT_TOUCH_UP);
    e=(eg_input_event_t){.source=EG_INPUT_BUTTON,.kind=EG_INPUT_PRESS,.value=1};
    for (unsigned i=0;i<EG_INPUT_CAPACITY;i++) { e.value=(int16_t)(i+1);assert(!eg_input_submit(&input,&e)); }
    for (unsigned i=0;i<66000;i++) assert(eg_input_submit(&input,&e)==ESP_ERR_NO_MEM);
    assert(!eg_input_status(&input,&s)&&s.rejected==UINT16_MAX&&s.pending==EG_INPUT_CAPACITY);
    for (unsigned i=0;i<EG_INPUT_CAPACITY;i++) { assert(!eg_input_take(&input,&out));assert(out.value==(int16_t)(i+1)); }
    e.value=0;
    assert(eg_input_submit(&input,&e)==ESP_ERR_INVALID_ARG);
    e=(eg_input_event_t){.source=EG_INPUT_ENCODER,.kind=EG_INPUT_ROTATE,.value=-3};
    assert(!eg_input_submit(&input,&e));
    events.dispatching=true;
    assert(eg_input_submit(&input,&e)==ESP_ERR_INVALID_STATE);
    assert(eg_input_take(&input,&out)==ESP_ERR_INVALID_STATE);
    assert(eg_input_shutdown(&input)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(!eg_input_take(&input,&out)&&out.value==-3);
    assert(!eg_input_shutdown(&input)&&!caps.ready);
    assert(eg_input_submit(&input,&e)==ESP_ERR_INVALID_STATE);
}

static unsigned boots;
static eg_display_t boot_display;
static eg_touch_t boot_touch;
static eg_input_t boot_input;
static int32_t core_init(void) { ++boots; return ESP_OK; }
static int32_t d_init(void) { return eg_display_init(&boot_display,NULL,&caps,&events); }
static int32_t t_init(void) { return eg_touch_init(&boot_touch,NULL,&caps,&events); }
static int32_t i_init(void) { return eg_input_init(&boot_input,&caps,&events); }
static int32_t d_stop(void) { return eg_display_shutdown(&boot_display); }
static int32_t t_stop(void) { return eg_touch_shutdown(&boot_touch); }
static int32_t i_stop(void) { return eg_input_shutdown(&boot_input); }
static void test_boot(bool safe)
{
    eg_lifecycle_t l;
    static const eg_manager_t mgrs[]={
        {.id=0,.name="core",.flags=EG_MANAGER_REQUIRED,.init=core_init},
        {.id=1,.name="display",.flags=EG_MANAGER_BOOT,.dependencies=1,.init=d_init,.stop=d_stop},
        {.id=2,.name="touch",.flags=EG_MANAGER_BOOT,.dependencies=1,.init=t_init,.stop=t_stop},
        {.id=3,.name="input",.flags=EG_MANAGER_BOOT,.dependencies=1,.init=i_init,.stop=i_stop}
    };
    assert(eg_lifecycle_init(&l,mgrs,4,&events));
    assert(eg_lifecycle_boot(&l,safe)==(safe?EG_BOOT_SAFE:EG_BOOT_NORMAL));
    assert(caps.ready==(safe?0:EG_CAP_INPUT));
    assert(boot_display.initialized==!safe&&boot_touch.initialized==!safe&&boot_input.initialized==!safe);
    assert(eg_lifecycle_shutdown(&l)&&!caps.ready);
}

int main(void)
{
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_DISPLAY|EG_CAP_TOUCH|EG_CAP_INPUT));
    test_display(); test_touch(); test_input();
    test_boot(true);test_boot(false);
    assert(boots==2);
    return 0;
}
