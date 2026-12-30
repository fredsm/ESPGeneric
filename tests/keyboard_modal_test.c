#include <assert.h>
#include <string.h>
#include "eg_keyboard_modal.h"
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
static eg_keyboard_t keyboard;
static eg_keyboard_modal_t modal;
static eg_touch_sample_t sample;
static char work[10],destination[10];
static unsigned forwarded,validations;
static bool open_from_sink, reject;
static eg_keyboard_layout_request_t geometry;
static eg_keyboard_request_t request;

static esp_err_t lease(void *ctx,uint8_t owner){(void)ctx;(void)owner;return ESP_OK;}
static esp_err_t panel_switch(void *ctx){(void)ctx;return ESP_OK;}
static esp_err_t panel_write(void *ctx,const eg_display_region_t *r,const void *p,size_t n)
{(void)ctx;(void)r;(void)p;(void)n;assert(false);return ESP_FAIL;}
static esp_err_t read_touch(void *ctx,eg_touch_sample_t *s){(void)ctx;*s=sample;return ESP_OK;}
static const eg_display_provider_t panel={.start=panel_switch,.stop=panel_switch,.write=panel_write,
    .info={.width=800,.height=480,.format=EG_DISPLAY_RGB565}};
static const eg_touch_provider_t digit={.start=panel_switch,.stop=panel_switch,.read=read_touch,.width=800,.height=480};
static const eg_tool_binding_t binding={.admit=lease,.retire=lease,.events=&events,
    .foreground_owner=16,.background_owner=EG_RESOURCE_NO_OWNER};
static const eg_tool_descriptor_t catalog[]={{.id=1,.name="one"},{.id=2,.name="two"},{.id=3,.name="three"}};

static esp_err_t validate(void *context,const char *text,uint16_t length)
{
    (void)context;++validations;assert(text[length]==0);
    assert(eg_keyboard_modal_close(&modal)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_modal_relayout(&modal,&geometry)==ESP_ERR_INVALID_STATE);
    return reject?ESP_ERR_INVALID_ARG:ESP_OK;
}
static esp_err_t sink(void *context,uint16_t tool,const eg_input_event_t *e)
{
    (void)context;(void)tool;++forwarded;
    if(open_from_sink&&e->kind==EG_INPUT_RELEASE){
        open_from_sink=false;
        assert(!eg_keyboard_modal_open(&modal,&keyboard,&router,&request,&geometry));
        uint8_t processed=9;assert(eg_ui_input_pump(&router,1,&processed)==ESP_ERR_INVALID_STATE&&!processed);
    }
    return ESP_OK;
}
static void seed(void)
{
    memset(work,'W',sizeof(work));memset(destination,'D',sizeof(destination));
    memcpy(destination,"old",4);
    request=(eg_keyboard_request_t){.workspace=work,.destination=destination,.workspace_capacity=sizeof(work),
        .destination_capacity=sizeof(destination),.maximum=7,.allow_empty=true,.sensitive=true,.validate=validate};
}
static void setup(bool provider)
{
    router=(eg_ui_input_t){0};ui=(eg_ui_t){0};input=(eg_input_t){0};tools=(eg_tools_t){0};
    display=(eg_display_t){0};keyboard=(eg_keyboard_t){0};modal=(eg_keyboard_modal_t){0};
    touch=(eg_touch_t){0};gestures=(eg_gestures_t){0};forwarded=validations=0;open_from_sink=reject=false;
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_DISPLAY|EG_CAP_UI|EG_CAP_INPUT|EG_CAP_TOUCH|EG_CAP_KEYBOARD));
    assert(eg_tools_init(&tools,catalog,3,&caps));assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&display,provider?&panel:NULL,&caps,&events));assert(!eg_input_init(&input,&caps,&events));
    assert(!eg_ui_init(&ui,&tools,&display));assert(!eg_ui_input_init(&router,&ui,&input,NULL,sink,NULL));
    assert(!eg_keyboard_init(&keyboard,&caps,&events));seed();
    geometry=(eg_keyboard_layout_request_t){.viewport={.x=20,.y=40,.width=760,.height=400},.font_width=6,.font_height=8,
        .input_methods=EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL};
}
static void cleanup(void)
{
    assert(!eg_ui_input_shutdown(&router));assert(!eg_keyboard_shutdown(&keyboard));assert(!eg_ui_shutdown(&ui));
    assert(!eg_input_shutdown(&input));assert(eg_tools_shutdown(&tools));assert(!eg_display_shutdown(&display));
}
static void event(uint8_t source,uint8_t kind,int16_t value,uint16_t x,uint16_t y)
{assert(!eg_input_submit(&input,&(eg_input_event_t){.source=source,.kind=kind,.value=value,.x=x,.y=y}));}
static void key(uint8_t source,uint8_t kind,int16_t value){event(source,kind,value,0,0);}
static void click(uint8_t source,int16_t value){key(source,EG_INPUT_PRESS,value);key(source,EG_INPUT_RELEASE,value);}
static void pump(uint8_t expected){uint8_t n=99;assert(!eg_ui_input_pump(&router,8,&n)&&n==expected);}
static void edge(uint8_t source,uint8_t kind,uint16_t x,uint16_t y){event(source,kind,0,x,y);}
static void tap(uint16_t x,uint16_t y)
{edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,x,y);edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,x,y);edge(EG_INPUT_TOUCH,EG_INPUT_TAP,x,y);}
static eg_keyboard_key_t find(uint8_t action,char c)
{
    eg_keyboard_mode_view_t v;assert(!eg_keyboard_mode_view(&keyboard,modal.token,&modal.layout,&v));
    for(uint8_t i=0;i<eg_keyboard_mode_page_count(&modal.layout,(eg_keyboard_mode_t)v.mode,v.page);i++){
        eg_keyboard_key_t k;assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)v.mode,v.page,i,&k));
        if(k.action==action&&(action!=EG_KEYBOARD_KEY_CHARACTER||k.character==c))return k;
    }
    assert(false);return (eg_keyboard_key_t){0};
}
static void press(uint8_t action,char c)
{eg_keyboard_key_t k=find(action,c);tap(k.rect.x,k.rect.y);pump(3);}
static void focus_press(uint8_t action,char c)
{
    eg_keyboard_key_t k=find(action,c);uint8_t index;
    assert(eg_keyboard_mode_page_hit(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,k.rect.x,k.rect.y,&index));
    int16_t delta=(int16_t)index-(int16_t)eg_keyboard_modal_focus(&modal);
    if(delta){key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,delta);pump(1);}
    click(EG_INPUT_ENCODER,1);pump(2);
}
static void text(const char *s)
{eg_keyboard_view_t v;assert(!eg_keyboard_view(&keyboard,modal.token,&v));assert(!strcmp(v.text,s));}
static void cancelled(void)
{
    assert(modal.result==EG_KEYBOARD_MODAL_CANCELLED&&!modal.token&&!router.modal&&!eg_keyboard_active(&keyboard));
    for(unsigned i=0;i<8;i++)assert(!work[i]);
    assert(work[8]=='W'&&destination[8]=='D'&&!strcmp(destination,"old"));
}
static void begin(void)
{seed();assert(!eg_keyboard_modal_open(&modal,&keyboard,&router,&request,&geometry));assert(modal.result==EG_KEYBOARD_MODAL_ACTIVE);}
int main(void)
{
    setup(false);
    assert(eg_keyboard_modal_open(&modal,&keyboard,&router,&request,&geometry)==ESP_ERR_INVALID_STATE);
    assert(work[0]=='W'&&!strcmp(destination,"old"));cleanup();
    setup(true);
    assert(eg_keyboard_modal_open(&modal,&keyboard,&router,&request,&geometry)==ESP_ERR_INVALID_STATE);
    assert(!eg_display_start(&display));assert(!eg_ui_input_start(&router));
    eg_keyboard_layout_request_t invalid=geometry;invalid.viewport.x=100;
    assert(eg_keyboard_modal_open(&modal,&keyboard,&router,&request,&invalid)==ESP_ERR_INVALID_ARG&&work[0]=='W');
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,1);pump(1);assert(eg_ui_input_focus(&router)==1);
    /* Stale queued input is not interpreted on modal open. */
    click(EG_INPUT_BUTTON,1);begin();pump(2);text("");
    assert(eg_ui_input_focus(&router)==EG_UI_FOCUS_NONE&&eg_keyboard_modal_focus(&modal)==0);
    eg_keyboard_key_t q=find(EG_KEYBOARD_KEY_CHARACTER,'q'),w=find(EG_KEYBOARD_KEY_CHARACTER,'w');
    /* Reject raw taps, cross-source releases, down in margin, drag,
     * holds and swipes. They must not reach the parent. */
    edge(EG_INPUT_TOUCH,EG_INPUT_TAP,q.rect.x,q.rect.y);pump(1);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,q.rect.x,q.rect.y);
    edge(EG_INPUT_VIRTUAL,EG_INPUT_TOUCH_UP,q.rect.x,q.rect.y);
    edge(EG_INPUT_VIRTUAL,EG_INPUT_TAP,q.rect.x,q.rect.y);pump(3);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,0,0);edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,q.rect.x,q.rect.y);
    edge(EG_INPUT_TOUCH,EG_INPUT_TAP,q.rect.x,q.rect.y);pump(3);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,q.rect.x,q.rect.y);edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_MOVE,w.rect.x,w.rect.y);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,q.rect.x,q.rect.y);edge(EG_INPUT_TOUCH,EG_INPUT_TAP,q.rect.x,q.rect.y);pump(4);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,q.rect.x,q.rect.y);edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,q.rect.x,q.rect.y);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_HOLD,q.rect.x,q.rect.y);pump(3);text("");
    assert(!ui.current&&!forwarded);
    /* Real gesture provider, not fabricated TAP-only dispatch. */
    assert(!eg_touch_init(&touch,&digit,&caps,&events));assert(!eg_touch_start(&touch));
    assert(!eg_gestures_init(&gestures,&input,&touch));
    sample=(eg_touch_sample_t){.pressed=true,.x=q.rect.x,.y=q.rect.y};
    assert(!eg_gestures_poll(&gestures,0));pump(1);
    sample=(eg_touch_sample_t){0};assert(!eg_gestures_poll(&gestures,20));pump(2);text("q");
    assert(!eg_gestures_shutdown(&gestures));assert(!eg_touch_shutdown(&touch));
    /* Casing/mode/page boundaries drop previously queued events. */
    eg_keyboard_key_t casing=find(EG_KEYBOARD_KEY_CASE,0);tap(casing.rect.x,casing.rect.y);tap(w.rect.x,w.rect.y);
    pump(6);text("q");assert(eg_keyboard_modal_focus(&modal)==0);
    press(EG_KEYBOARD_KEY_CHARACTER,'w');text("qW");
    uint8_t old_focus=eg_keyboard_modal_focus(&modal);key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,INT16_MIN);pump(1);
    int32_t expected=((int32_t)old_focus+INT16_MIN)%modal.count;if(expected<0)expected+=modal.count;
    assert(eg_keyboard_modal_focus(&modal)==expected);
    click(EG_INPUT_BUTTON,5);pump(2);assert(eg_keyboard_modal_focus(&modal)==(expected+1)%modal.count);
    click(EG_INPUT_BUTTON,4);pump(2);assert(eg_keyboard_modal_focus(&modal)==expected);
    key(EG_INPUT_BUTTON,EG_INPUT_PRESS,1);key(EG_INPUT_VIRTUAL,EG_INPUT_RELEASE,1);pump(2);text("qW");
    key(EG_INPUT_BUTTON,EG_INPUT_LONG_PRESS,1);key(EG_INPUT_BUTTON,EG_INPUT_RELEASE,1);pump(2);text("qW");
    /* Rotary focus selection uses the same semantic action. */
    key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,(int16_t)-(int16_t)eg_keyboard_modal_focus(&modal));pump(1);
    click(EG_INPUT_ENCODER,1);pump(2);text("qW1");
    click(EG_INPUT_BUTTON,3);click(EG_INPUT_BUTTON,1);pump(4);cancelled();
    assert(!ui.current&&eg_ui_input_focus(&router)==1);
    /* Open inside the existing tool sink. The queued parent click cannot
     * insert a key, and global navigation stays inside modal ownership. */
    assert(!eg_ui_open(&ui,2));pump(0);seed();open_from_sink=true;
    click(EG_INPUT_BUTTON,1);click(EG_INPUT_BUTTON,1);pump(4);
    assert(ui.current==2&&forwarded==1);text("");
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,200,300);edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,200,100);
    edge(EG_INPUT_TOUCH,EG_INPUT_SWIPE_UP,200,100);pump(3);assert(ui.current==2&&forwarded==1);
    press(EG_KEYBOARD_KEY_CHARACTER,'q');reject=true;press(EG_KEYBOARD_KEY_ENTER,0);
    assert(modal.last_error==ESP_ERR_INVALID_ARG&&validations==1);text("q");
    reject=false;press(EG_KEYBOARD_KEY_ENTER,0);
    assert(modal.result==EG_KEYBOARD_MODAL_CONFIRMED&&!router.modal&&!strcmp(destination,"q")&&ui.current==2);
    for(unsigned i=0;i<8;i++)assert(!work[i]);
    click(EG_INPUT_BUTTON,1);pump(2);assert(forwarded==2);
    begin();
    for(unsigned i=0;i<7;i++)press(EG_KEYBOARD_KEY_CHARACTER,'q');
    press(EG_KEYBOARD_KEY_CHARACTER,'w');assert(modal.last_error==ESP_ERR_NO_MEM);text("qqqqqqq");
    press(EG_KEYBOARD_KEY_BACKSPACE,0);assert(!modal.last_error);text("qqqqqq");
    assert(!eg_keyboard_modal_close(&modal));cancelled();
    /* Relayout clears input edges, preserves text/mode/case and rejects
     * invalid geometry transactionally. */
    begin();press(EG_KEYBOARD_KEY_CASE,0);press(EG_KEYBOARD_KEY_CHARACTER,'q');
    q=find(EG_KEYBOARD_KEY_CHARACTER,'q');edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,q.rect.x,q.rect.y);pump(1);
    eg_keyboard_layout_request_t small=geometry;small.viewport=(eg_keyboard_rect_t){.width=68,.height=66};
    assert(!eg_keyboard_modal_relayout(&modal,&small)&&modal.layout.kind==EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    edge(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,q.rect.x,q.rect.y);edge(EG_INPUT_TOUCH,EG_INPUT_TAP,q.rect.x,q.rect.y);pump(2);
    text("Q");assert(eg_keyboard_modal_relayout(&modal,&invalid)==ESP_ERR_INVALID_ARG);
    press(EG_KEYBOARD_KEY_PAGE_NEXT,0);press(EG_KEYBOARD_KEY_CHARACTER,'e');text("QE");
    click(EG_INPUT_BUTTON,2);pump(2);cancelled();assert(ui.current==2);
    /* External route change cancels without restoring an obsolete parent. */
    begin();click(EG_INPUT_BUTTON,1);assert(!eg_ui_open(&ui,3));pump(2);cancelled();assert(ui.current==3);
    /* No touch selection on physical-only geometry; no physical select
     * or rotary on touch-only geometry (Back/Home still cancel). */
    eg_keyboard_layout_request_t wide=geometry;
    geometry.input_methods=EG_KEYBOARD_PHYSICAL;geometry.viewport=(eg_keyboard_rect_t){.width=80,.height=160};
    begin();assert(modal.layout.kind==EG_KEYBOARD_LAYOUT_SPLIT_QWERTY);
    q=find(EG_KEYBOARD_KEY_CHARACTER,'q');tap(q.rect.x,q.rect.y);pump(3);text("");
    focus_press(EG_KEYBOARD_KEY_CASE,0);
    focus_press(EG_KEYBOARD_KEY_PAGE_NEXT,0);focus_press(EG_KEYBOARD_KEY_CHARACTER,'y');text("Y");
    focus_press(EG_KEYBOARD_KEY_NUMERIC,0);focus_press(EG_KEYBOARD_KEY_CHARACTER,'7');text("Y7");
    assert(!eg_keyboard_modal_close(&modal));cancelled();
    geometry=wide;geometry.input_methods=EG_KEYBOARD_TOUCH;begin();key(EG_INPUT_ENCODER,EG_INPUT_ROTATE,1);click(EG_INPUT_BUTTON,1);pump(3);
    text("");assert(eg_keyboard_modal_focus(&modal)==EG_UI_FOCUS_NONE);
    click(EG_INPUT_BUTTON,2);pump(2);cancelled();
    geometry.input_methods=EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL;
    /* Losing display does not consume pending queue, but wipes modal. */
    begin();click(EG_INPUT_BUTTON,1);assert(!eg_display_stop(&display));
    uint8_t n=99;assert(eg_ui_input_pump(&router,8,&n)==ESP_ERR_INVALID_STATE&&!n&&input.count==2);cancelled();
    eg_input_event_t discarded;assert(!eg_input_take(&input,&discarded));assert(!eg_input_take(&input,&discarded));
    assert(!eg_display_start(&display));assert(!eg_ui_input_start(&router));
    begin();assert(eg_capabilities_set_ready(&caps,EG_CAP_KEYBOARD,false));pump(0);cancelled();
    assert(eg_capabilities_set_ready(&caps,EG_CAP_KEYBOARD,true));begin();assert(!eg_ui_input_stop(&router));cancelled();
    assert(!eg_ui_input_start(&router));begin();assert(!eg_ui_input_shutdown(&router));cancelled();
    assert(!eg_ui_input_init(&router,&ui,&input,NULL,sink,NULL));assert(!eg_ui_input_start(&router));
    begin();uint32_t stale=modal.token;
    assert(!eg_keyboard_shutdown(&keyboard));assert(!eg_keyboard_init(&keyboard,&caps,&events));
    uint32_t newer;seed();assert(!eg_keyboard_open(&keyboard,&request,&newer)&&newer>stale);
    pump(0);assert(modal.result==EG_KEYBOARD_MODAL_CANCELLED&&!router.modal&&eg_keyboard_active(&keyboard));
    assert(!eg_keyboard_cancel(&keyboard,newer));
    begin();assert(!eg_input_shutdown(&input));
    assert(eg_ui_input_pump(&router,8,&n)==ESP_ERR_INVALID_STATE&&!n);cancelled();
    cleanup();
    return 0;
}
