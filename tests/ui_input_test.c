#include <assert.h>
#include "eg_ui_input.h"
#include "eg_gestures.h"

static eg_ui_input_t router;
static eg_ui_t ui;
static eg_input_t input;
static eg_tools_t tools;
static eg_display_t display;
static eg_touch_t touch;
static eg_gestures_t gestures;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_touch_sample_t sample;
static unsigned forwarded, panel_calls;
static uint16_t last_tool;
static eg_input_event_t last_event;
static bool post_event, sink_error;

static esp_err_t lease(void *ctx,uint8_t owner) { (void)ctx;(void)owner;return ESP_OK; }
static esp_err_t panel_start(void *ctx) { (void)ctx;++panel_calls;return ESP_OK; }
static esp_err_t panel_stop(void *ctx) { (void)ctx;++panel_calls;return ESP_OK; }
static esp_err_t panel_write(void *ctx,const eg_display_region_t *r,const void *p,size_t n)
{ (void)ctx;(void)r;(void)p;(void)n;assert(false);return ESP_FAIL; }
static esp_err_t digitizer(void *ctx) { (void)ctx;return ESP_OK; }
static esp_err_t read_touch(void *ctx,eg_touch_sample_t *s) { (void)ctx;*s=sample;return ESP_OK; }
static const eg_display_provider_t panel={.start=panel_start,.stop=panel_stop,.write=panel_write,
    .info={.width=800,.height=480,.format=EG_DISPLAY_RGB565}};
static const eg_touch_provider_t digit={.start=digitizer,.stop=digitizer,.read=read_touch,.width=800,.height=480};
static const eg_tool_binding_t binding={.admit=lease,.retire=lease,.events=&events,
    .foreground_owner=16,.background_owner=EG_RESOURCE_NO_OWNER};

static void event(uint8_t source,uint8_t kind,int16_t value,uint16_t x,uint16_t y)
{
    assert(!eg_input_submit(&input,&(eg_input_event_t){.source=source,.kind=kind,.value=value,.x=x,.y=y}));
}
static void key(uint8_t source,uint8_t kind,int16_t value) { event(source,kind,value,0,0); }
static void click(uint8_t source,int16_t value) { key(source,EG_INPUT_PRESS,value);key(source,EG_INPUT_RELEASE,value); }
static void pump(uint8_t expected)
{
    uint8_t n=99;assert(!eg_ui_input_pump(&router,EG_INPUT_CAPACITY,&n) && n==expected);
}
static void touch_event(uint8_t source,uint8_t kind,uint16_t x,uint16_t y) { event(source,kind,0,x,y); }
static void gesture(uint8_t kind,uint16_t x,uint16_t y,uint16_t endx,uint16_t endy)
{
    touch_event(EG_INPUT_VIRTUAL,EG_INPUT_TOUCH_DOWN,x,y);
    touch_event(EG_INPUT_VIRTUAL,EG_INPUT_TOUCH_UP,endx,endy);
    touch_event(EG_INPUT_VIRTUAL,kind,endx,endy);
    pump(3);
}
static uint16_t route(void) { eg_ui_status_t s;assert(!eg_ui_status(&ui,&s));return s.current; }
static uint8_t page(void) { eg_ui_status_t s;assert(!eg_ui_status(&ui,&s));return s.page; }
static esp_err_t sink(void *ctx,uint16_t id,const eg_input_event_t *e)
{
    (void)ctx;
    ++forwarded;last_tool=id;last_event=*e;
    uint8_t n=99;
    assert(eg_ui_input_pump(&router,1,&n)==ESP_ERR_INVALID_STATE && !n);
    assert(eg_ui_input_stop(&router)==ESP_ERR_INVALID_STATE);
    if (post_event) { post_event=false;key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,1); }
    return sink_error ? ESP_FAIL : ESP_OK;
}

static void setup(bool has_panel,eg_tool_descriptor_t *catalog,size_t count)
{
    ui=(eg_ui_t){0};input=(eg_input_t){0};tools=(eg_tools_t){0};display=(eg_display_t){0};
    router=(eg_ui_input_t){0};touch=(eg_touch_t){0};gestures=(eg_gestures_t){0};
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_DISPLAY|EG_CAP_UI|EG_CAP_INPUT|EG_CAP_TOUCH));
    assert(eg_tools_init(&tools,catalog,count,&caps));assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&display,has_panel?&panel:NULL,&caps,&events));
    assert(!eg_input_init(&input,&caps,&events));assert(!eg_ui_init(&ui,&tools,&display));
    assert(eg_ui_input_init(&router,&ui,&input,&(eg_ui_keymap_t){.select=8,.back=8},sink,NULL)==ESP_ERR_INVALID_ARG);
    assert(eg_ui_input_init(&router,&ui,&input,&(eg_ui_keymap_t){.select=32768},sink,NULL)==ESP_ERR_INVALID_ARG);
    assert(!eg_ui_input_init(&router,&ui,&input,NULL,sink,NULL));
}
static void cleanup(void)
{
    assert(!eg_ui_input_shutdown(&router));assert(!eg_ui_shutdown(&ui));
    assert(!eg_input_shutdown(&input));assert(eg_tools_shutdown(&tools));assert(!eg_display_shutdown(&display));
}

int main(void)
{
    eg_tool_descriptor_t catalog[13];
    for (unsigned i=0;i<13;++i) catalog[i]=(eg_tool_descriptor_t){.id=(uint16_t)(i+1),.name="tool"};
    setup(false,catalog,13);
    click(EG_INPUT_BUTTON,1);
    assert(eg_ui_input_start(&router)==ESP_ERR_INVALID_STATE);
    uint8_t n=99;assert(eg_ui_input_pump(&router,8,&n)==ESP_ERR_INVALID_STATE && !n && input.count==2);
    assert(!panel_calls);
    cleanup();

    setup(true,catalog,13);
    assert(!eg_ui_set_grid(&ui,2,2));
    assert(eg_ui_input_start(&router)==ESP_ERR_INVALID_STATE);
    assert(!eg_display_start(&display));
    key(EG_INPUT_BUTTON,EG_INPUT_PRESS,1);
    assert(eg_ui_input_start(&router)==ESP_ERR_INVALID_STATE);
    eg_input_event_t discarded;assert(!eg_input_take(&input,&discarded));
    assert(!eg_ui_input_start(&router) && eg_ui_input_focus(&router)==0);
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,INT16_MAX);pump(1);
    assert(page()==3 && eg_ui_input_focus(&router)==0);
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,INT16_MIN);pump(1);
    assert(page()==0 && eg_ui_input_focus(&router)==0);
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,5);pump(1);
    assert(page()==1 && eg_ui_input_focus(&router)==1);
    key(EG_INPUT_BUTTON,EG_INPUT_PRESS,1);pump(1);assert(!route());
    key(EG_INPUT_BUTTON,EG_INPUT_RELEASE,1);pump(1);assert(route()==6 && eg_ui_input_focus(&router)==EG_UI_FOCUS_NONE);
    assert(eg_tools_quiescent(&tools)); /* selection never launches */
    key(EG_INPUT_BUTTON,EG_INPUT_PRESS,1);key(EG_INPUT_VIRTUAL,EG_INPUT_RELEASE,1);pump(2);assert(!forwarded);
    key(EG_INPUT_BUTTON,EG_INPUT_RELEASE,1);pump(1);assert(forwarded==1 && last_tool==6 && last_event.kind==EG_INPUT_RELEASE);
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,-2);pump(1);assert(forwarded==2 && last_event.value==-2);
    assert(!eg_ui_open(&ui,7));pump(0); /* external nav resets latches */
    key(EG_INPUT_BUTTON,EG_INPUT_PRESS,2);pump(1);assert(route()==7);
    key(EG_INPUT_BUTTON,EG_INPUT_LONG_PRESS,2);pump(1);assert(!route());
    key(EG_INPUT_BUTTON,EG_INPUT_RELEASE,2);pump(1);assert(!route());
    gesture(EG_INPUT_SWIPE_LEFT,500,100,100,100);assert(page()==2);
    gesture(EG_INPUT_SWIPE_RIGHT,100,100,500,100);assert(page()==1);
    gesture(EG_INPUT_TAP,0,0,20,20);assert(!route()); /* starts in margin */
    gesture(EG_INPUT_TAP,20,20,600,20);assert(!route()); /* different tile */
    gesture(EG_INPUT_TAP,20,20,20,20);assert(route()==5);
    unsigned before=forwarded;
    gesture(EG_INPUT_SWIPE_LEFT,500,100,100,100);
    assert(route()==5 && forwarded==before+1 && last_event.kind==EG_INPUT_SWIPE_LEFT);
    gesture(EG_INPUT_SWIPE_UP,100,350,100,100);
    assert(!route() && forwarded==before+1); /* no partial tool gesture */
    touch_event(EG_INPUT_TOUCH,EG_INPUT_TAP,20,20);pump(1);assert(!route());
    touch_event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,20,20);pump(1);
    touch_event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_CANCEL,20,20);pump(1);
    touch_event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,20,20);
    touch_event(EG_INPUT_TOUCH,EG_INPUT_TAP,20,20);pump(2);assert(!route());
    /* Real gesture provider -> same router, atomic UP+TAP. */
    assert(!eg_touch_init(&touch,&digit,&caps,&events));assert(!eg_touch_start(&touch));
    assert(!eg_gestures_init(&gestures,&input,&touch));
    sample=(eg_touch_sample_t){.pressed=true,.x=20,.y=20};assert(!eg_gestures_poll(&gestures,0));pump(1);
    sample=(eg_touch_sample_t){0};assert(!eg_gestures_poll(&gestures,20));pump(2);assert(route()==5);
    /* Queue snapshot and sink error leave untouched events for a later pump. */
    post_event=true;key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,2);pump(1);assert(input.count==1);pump(1);
    sink_error=true;key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,2);key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,3);
    assert(eg_ui_input_pump(&router,8,&n)==ESP_FAIL && n==1 && input.count==1);sink_error=false;pump(1);
    /* External route changes invalidate already queued events across budgets. */
    click(EG_INPUT_BUTTON,1);click(EG_INPUT_BUTTON,2);
    assert(!eg_ui_home(&ui));
    assert(!eg_ui_input_pump(&router,1,&n) && n==1 && input.count==3);
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,1);
#ifdef EG_LIMIT_INPUT_MAX
    extern bool test_pressure;
    test_pressure=true;
    pump(2);
    assert(input.count==2);
    extern void test_recover(void);
    test_recover();
    pump(2);
#else
    pump(4);
#endif
    assert(!route() && eg_ui_input_focus(&router)==1);
    /* A route changed by the first click must not receive queued clicks. */
    before=forwarded;
    click(EG_INPUT_BUTTON,1);click(EG_INPUT_BUTTON,1);
    assert(!eg_ui_input_pump(&router,2,&n) && n==2 && route() && input.count==2);
    assert(!eg_ui_input_pump(&router,1,&n) && n==1);
    pump(1);assert(forwarded==before);
    click(EG_INPUT_BUTTON,1);pump(2);assert(forwarded==before+1);
    assert(!eg_ui_home(&ui));pump(0);
    /* A display stop never consumes the pending queue. */
    click(EG_INPUT_BUTTON,1);
    assert(!eg_display_stop(&display));
    assert(eg_ui_input_pump(&router,8,&n)==ESP_ERR_INVALID_STATE && !n && input.count==2);
    assert(!eg_display_start(&display));assert(eg_ui_input_start(&router)==ESP_ERR_INVALID_STATE);
    assert(!eg_input_take(&input,&discarded));assert(!eg_input_take(&input,&discarded));
    assert(!eg_ui_input_start(&router));events.dispatching=true;
    assert(eg_ui_input_pump(&router,8,&n)==ESP_ERR_INVALID_STATE && !n);
    assert(eg_ui_input_shutdown(&router)==ESP_ERR_INVALID_STATE);events.dispatching=false;
    assert(!eg_gestures_shutdown(&gestures));assert(!eg_touch_shutdown(&touch));
    assert(!eg_ui_input_stop(&router));
    /* Borrowed custom map: disabled defaults don't navigate, configured key does. */
    assert(!eg_ui_input_shutdown(&router));
    const eg_ui_keymap_t custom={.select=42,.back=17};
    assert(!eg_ui_input_init(&router,&ui,&input,&custom,sink,NULL));assert(!eg_ui_input_start(&router));
    click(EG_INPUT_VIRTUAL,1);pump(2);assert(!route());
    click(EG_INPUT_VIRTUAL,42);pump(2);assert(route()==5);
    click(EG_INPUT_VIRTUAL,17);pump(2);assert(!route());
    cleanup();
    setup(true,NULL,0);assert(!eg_display_start(&display));assert(!eg_ui_input_start(&router));
    assert(eg_ui_input_focus(&router)==EG_UI_FOCUS_NONE);key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,5);pump(1);
    click(EG_INPUT_VIRTUAL,1);pump(2);assert(!route() && !page());
    cleanup();
    return 0;
}
