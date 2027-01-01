#include <assert.h>
#include <string.h>
#include "eg_keyboard_render.h"
#include "../main/keyboard_reference.h"

static eg_ui_t ui;
static eg_input_t input;
static eg_ui_input_t router;
static eg_tools_t tools;
static eg_display_t display;
static eg_ui_render_t parent;
static eg_keyboard_t keyboard;
static eg_keyboard_modal_t modal;
static eg_keyboard_render_t renderer;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_display_provider_t panel;
static uint8_t scratch[EG_UI_RENDER_SCRATCH],last[EG_UI_RENDER_SCRATCH];
static char work[130],destination[130];
static unsigned writes;
static uint32_t checksum;
static bool fault,restrict_region;
static eg_display_region_t allowed;
static eg_keyboard_layout_request_t geometry;
static eg_keyboard_request_t request;

static esp_err_t lease(void *ctx,uint8_t owner){(void)ctx;(void)owner;return ESP_OK;}
static esp_err_t start(void *ctx){(void)ctx;return ESP_OK;}
static esp_err_t write(void *ctx,const eg_display_region_t *rect,const void *data,size_t bytes)
{
    (void)ctx;
    assert(rect->width&&rect->height&&bytes&&bytes<=EG_UI_RENDER_SCRATCH);
    assert((uint32_t)rect->x+rect->width<=panel.info.width&&(uint32_t)rect->y+rect->height<=panel.info.height);
    size_t row=panel.info.format==EG_DISPLAY_MONO1?(rect->width+7u)/8u:rect->width*(panel.info.format==EG_DISPLAY_RGB565?2u:3u);
    assert(bytes==row*rect->height);
    if(restrict_region){
        assert(rect->x>=allowed.x&&rect->y>=allowed.y);
        assert((uint32_t)rect->x+rect->width<=(uint32_t)allowed.x+allowed.width);
        assert((uint32_t)rect->y+rect->height<=(uint32_t)allowed.y+allowed.height);
    }
    ++writes;memcpy(last,data,bytes);
    const uint8_t *p=data;
    for(size_t i=0;i<bytes;i++)checksum=(checksum^p[i])*UINT32_C(16777619);
    return fault?ESP_FAIL:ESP_OK;
}
static const eg_tool_binding_t binding={.admit=lease,.retire=lease,.events=&events,
    .foreground_owner=16,.background_owner=EG_RESOURCE_NO_OWNER};
static unsigned invocations;
static esp_err_t wait_start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *args,size_t n,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)now;
    assert(n==1&&args[0].type==EG_TOOL_VALUE_U32&&args[0].value.number==60000);
    ++invocations;next->complete=true;return ESP_OK;
}
static esp_err_t wait_step(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{(void)ctx;(void)owner;(void)now;(void)next;return ESP_OK;}
static esp_err_t wait_stop(void *ctx,uint8_t owner,eg_tool_exit_t why)
{(void)ctx;(void)owner;(void)why;return ESP_OK;}
static const eg_tool_ops_t wait_ops={.start=wait_start,.step=wait_step,.stop=wait_stop,.argument_types={EG_TOOL_VALUE_U32}};
static const eg_tool_descriptor_t catalog[]={{.id=1,.name="PARENT"},{.id=3,.name="Wait milliseconds",.ops=&wait_ops}};

static void setup(uint16_t width,uint16_t height,uint8_t format,uint8_t methods)
{
    ui=(eg_ui_t){0};input=(eg_input_t){0};router=(eg_ui_input_t){0};tools=(eg_tools_t){0};display=(eg_display_t){0};
    parent=(eg_ui_render_t){0};keyboard=(eg_keyboard_t){0};modal=(eg_keyboard_modal_t){0};renderer=(eg_keyboard_render_t){0};
    writes=0;checksum=0;fault=restrict_region=false;eg_events_init(&events);
    panel=(eg_display_provider_t){.start=start,.stop=start,.write=write,.info={width,height,format}};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_DISPLAY|EG_CAP_UI|EG_CAP_INPUT|EG_CAP_KEYBOARD));
    assert(eg_tools_init(&tools,catalog,2,&caps));assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&display,&panel,&caps,&events));assert(!eg_input_init(&input,&caps,&events));
    assert(!eg_ui_init(&ui,&tools,&display));assert(!eg_ui_input_init(&router,&ui,&input,NULL,NULL,NULL));
    assert(!eg_keyboard_init(&keyboard,&caps,&events));assert(!eg_ui_render_init(&parent,&ui,&display));
    assert(!eg_display_start(&display));assert(!eg_ui_input_start(&router));
    geometry=(eg_keyboard_layout_request_t){.viewport={.width=width,.height=height},.font_width=6,.font_height=8,.input_methods=methods};
}
static void seed(const char *initial,bool sensitive)
{
    memset(work,'W',sizeof(work));memset(destination,'D',sizeof(destination));memcpy(destination,"old",4);
    request=(eg_keyboard_request_t){.workspace=work,.destination=destination,.workspace_capacity=sizeof(work),
        .destination_capacity=sizeof(destination),.maximum=127,.allow_empty=true,.sensitive=sensitive,
        .initial=initial,.initial_length=strlen(initial)};
}
static void cleanup(void)
{
    assert(!eg_ui_input_shutdown(&router));assert(!eg_keyboard_shutdown(&keyboard));assert(!eg_ui_shutdown(&ui));
    assert(!eg_input_shutdown(&input));assert(eg_tools_shutdown(&tools));assert(!eg_display_shutdown(&display));
}
static void drain(void)
{
    bool pending=true;unsigned loops=0;
    while(pending){
        unsigned before=writes;
        assert(!eg_keyboard_render_step(&renderer,&modal,&parent,eg_ui_input_focus(&router),255,scratch,sizeof(scratch),&pending));
        assert(writes-before<=EG_UI_RENDER_PACKET_LIMIT&&++loops<10000);
    }
    unsigned before=writes;
    assert(!eg_keyboard_render_step(&renderer,&modal,&parent,eg_ui_input_focus(&router),1,scratch,sizeof(scratch),&pending)&&!pending&&writes==before);
}
static void open(const char *initial,bool sensitive)
{
    seed(initial,sensitive);
    assert(!eg_keyboard_render_open(&renderer,&modal,&keyboard,&router,&request,&geometry));
    assert(modal.result==EG_KEYBOARD_MODAL_ACTIVE&&!modal.binding.methods);
    assert(renderer.preview.height>=8&&renderer.preview.y+renderer.preview.height<=modal.layout.region.y);
}
static void event(uint8_t source,uint8_t kind,int16_t value,uint16_t x,uint16_t y)
{assert(!eg_input_submit(&input,&(eg_input_event_t){.source=source,.kind=kind,.value=value,.x=x,.y=y}));}
static void click(uint8_t code)
{event(EG_INPUT_BUTTON,EG_INPUT_PRESS,code,0,0);event(EG_INPUT_BUTTON,EG_INPUT_RELEASE,code,0,0);}
static void pump(uint8_t expected)
{uint8_t n=99;assert(!eg_ui_input_pump(&router,8,&n)&&n==expected);}
static eg_keyboard_key_t find(uint8_t action,char c)
{
    for(uint8_t i=0;i<modal.count;i++){
        eg_keyboard_key_t k;assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,i,&k));
        if(k.action==action&&(action!=EG_KEYBOARD_KEY_CHARACTER||k.character==c))return k;
    }
    assert(false);return (eg_keyboard_key_t){0};
}
static void tap(uint8_t action,char c)
{
    eg_keyboard_key_t k=find(action,c);
    event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,0,k.rect.x,k.rect.y);
    event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,0,k.rect.x,k.rect.y);
    event(EG_INPUT_TOUCH,EG_INPUT_TAP,0,k.rect.x,k.rect.y);
}
static void text(const char *expected)
{eg_keyboard_view_t v;assert(!eg_keyboard_view(&keyboard,modal.token,&v)&&!strcmp(v.text,expected));}
static void wipe_check(void)
{
    for(unsigned i=0;i<128;i++)assert(!work[i]);
    assert(work[128]=='W'&&destination[128]=='D');
}
static void glyph(char c,bool exact,uint8_t out[8])
{
    uint16_t x=0,y=0;eg_display_region_t p={0,0,6,8};
    if(exact)assert(!eg_render_keyboard_packet(&display,&p,&c,1,1,1,0,0,0,scratch,sizeof(scratch),&x,&y));
    else assert(!eg_render_label_packet(&display,&p,&c,1,1,1,0,scratch,sizeof(scratch),&x,&y));
    assert(!x&&y==8);memcpy(out,last,8);
}
static void glyphs(void)
{
    setup(128,64,EG_DISPLAY_MONO1,EG_KEYBOARD_PHYSICAL);
    uint8_t fallback[8],a[8],b[8],star[8];
    glyph('?',true,fallback);
    for(char c='a';c<='z';c++){
        glyph(c,true,a);glyph((char)(c-'a'+'A'),true,b);assert(memcmp(a,b,8));
        glyph(c,false,a);assert(!memcmp(a,b,8)); /* ordinary renderer unchanged */
    }
    for(unsigned c=33;c<=126;c++){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='?')continue;
        glyph((char)c,true,a);assert(memcmp(a,fallback,8));
    }
    glyph(EG_RENDER_KEYBOARD_BACKSPACE,true,a);assert(memcmp(a,fallback,8));
    glyph('*',true,star);
    uint16_t x=0,y=0;eg_display_region_t p={0,0,6,8};
    assert(!eg_render_keyboard_packet(&display,&p,NULL,1,1,1,0,EG_RENDER_KEYBOARD_MASK,0,scratch,sizeof(scratch),&x,&y));
    assert(!memcmp(star,last,8)); /* no plaintext pointer needed */
    x=y=0;p.width=18;
    assert(!eg_render_keyboard_packet(&display,&p,NULL,1,1,1,0,EG_RENDER_KEYBOARD_MASK|EG_RENDER_KEYBOARD_CARET|EG_RENDER_KEYBOARD_ERROR,
        1,scratch,sizeof(scratch),&x,&y)&&y==8);
    cleanup();
}
static void sizes(void)
{
    const struct {uint16_t w,h;uint8_t format,methods;} cases[]={
        {800,480,EG_DISPLAY_RGB565,EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL},
        {480,800,EG_DISPLAY_RGB565,EG_KEYBOARD_TOUCH},
        {240,240,EG_DISPLAY_RGB888,EG_KEYBOARD_TOUCH},
        {128,160,EG_DISPLAY_RGB565,EG_KEYBOARD_TOUCH},
        {80,160,EG_DISPLAY_RGB565,EG_KEYBOARD_PHYSICAL},
        {128,64,EG_DISPLAY_MONO1,EG_KEYBOARD_PHYSICAL}};
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++){
        setup(cases[i].w,cases[i].h,cases[i].format,cases[i].methods);
        open("hello",false);click(1);pump(2);text("hello");
        /* Queue a click during paint; refresh at the completed frame
         * discards those edges instead of activating the now-visible key. */
        click(1);drain();pump(2);text("hello");
        assert(modal.binding.methods==cases[i].methods&&!parent.valid);
        assert(!eg_keyboard_modal_close(&modal));wipe_check();drain();assert(parent.valid);
        cleanup();
    }
}
static void incremental(void)
{
    setup(320,240,EG_DISPLAY_RGB565,EG_KEYBOARD_TOUCH);
    open("",false);drain();
    allowed=(eg_display_region_t){renderer.preview.x,renderer.preview.y,renderer.preview.width,renderer.preview.height};
    restrict_region=true;unsigned before=writes;
    tap(EG_KEYBOARD_KEY_CHARACTER,'q');pump(3);drain();assert(writes>before);text("q");
    before=writes;
    tap(EG_KEYBOARD_KEY_BACKSPACE,0);tap(EG_KEYBOARD_KEY_CHARACTER,'w');
#ifdef EG_LIMIT_INPUT_MAX
    pump(4);pump(2);
#else
    pump(6);
#endif
    text("w");drain();assert(writes>before); /* same length/cursor, different text */
    restrict_region=false;
    tap(EG_KEYBOARD_KEY_CASE,0);pump(3);assert(!modal.binding.methods);
    tap(EG_KEYBOARD_KEY_CHARACTER,'w');pump(3);text("w"); /* not yet painted */
    drain();tap(EG_KEYBOARD_KEY_CHARACTER,'w');pump(3);text("wW");drain();
    eg_keyboard_layout_request_t small=geometry;small.viewport.width=80;small.viewport.height=160;
    assert(!eg_keyboard_render_relayout(&renderer,&modal,&small)&&!modal.binding.methods);
    drain();text("wW");assert(modal.layout.kind==EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    assert(!eg_keyboard_modal_close(&modal));wipe_check();drain();
    cleanup();
}
static void focus_and_loss(void)
{
    setup(320,240,EG_DISPLAY_RGB565,EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL);
    open("",false);drain();
    eg_keyboard_key_t first,second;
    assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,0,&first));
    assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,1,&second));
    allowed=(eg_display_region_t){first.rect.x,first.rect.y,
        (uint16_t)(second.rect.x+second.rect.width-first.rect.x),first.rect.height};
    restrict_region=true;unsigned before=writes;
    event(EG_INPUT_ENCODER,EG_INPUT_ROTATE,1,0,0);pump(1);drain();
    assert(writes>before&&eg_keyboard_modal_focus(&modal)==1);
    restrict_region=false;
    eg_keyboard_layout_request_t invalid=geometry;invalid.viewport.height=5;
    assert(eg_keyboard_render_relayout(&renderer,&modal,&invalid)==ESP_ERR_NOT_SUPPORTED);
    assert(modal.binding.methods==geometry.input_methods);
    tap(EG_KEYBOARD_KEY_NUMERIC,0);pump(3);assert(!modal.binding.methods);drain();
    assert(modal.mode==EG_KEYBOARD_MODE_NUMERIC&&eg_keyboard_modal_focus(&modal)==0);
    assert(!eg_display_stop(&display));bool pending=true;before=writes;
    assert(eg_keyboard_render_step(&renderer,&modal,&parent,0,1,scratch,sizeof(scratch),&pending)==ESP_ERR_INVALID_STATE&&!pending);
    assert(writes==before&&modal.result==EG_KEYBOARD_MODAL_CANCELLED&&!router.modal&&!parent.valid);wipe_check();
    cleanup();
}
static uint32_t preview_frame(const char *initial,bool sensitive)
{
    open(initial,sensitive);checksum=UINT32_C(2166136261);drain();
    uint32_t value=checksum;
    assert(!eg_keyboard_modal_close(&modal));wipe_check();drain();
    return value;
}
static void masking(void)
{
    setup(128,64,EG_DISPLAY_MONO1,EG_KEYBOARD_PHYSICAL);
    /* Same-length secrets, including punctuation and differing case,
     * produce identical display packets. Ordinary input does not. */
    assert(preview_frame("abcdef!123",true)==preview_frame("HJKLMN?987",true));
    assert(preview_frame("abcdef!123",false)!=preview_frame("HJKLMN?987",false));
    char long_text[128];memset(long_text,'x',127);long_text[127]=0;
    open(long_text,true);drain();text(long_text); /* horizontal scroll at end */
    click(1);pump(2);assert(modal.last_error==ESP_ERR_NO_MEM);drain(); /* error + masked preview */
    assert(!eg_keyboard_modal_close(&modal));wipe_check();drain();
    open("secret",true);fault=true;bool pending=true;
    assert(eg_keyboard_render_step(&renderer,&modal,&parent,0,1,scratch,sizeof(scratch),&pending)==ESP_FAIL&&!pending);
    assert(modal.result==EG_KEYBOARD_MODAL_CANCELLED&&!router.modal&&!parent.valid);wipe_check();
    fault=false;assert(!eg_display_stop(&display));cleanup();
}
static esp_err_t validate_wait(void *ctx,const char *text,uint16_t length)
{(void)ctx;return eg_reference_wait_value(text,length)?ESP_OK:ESP_ERR_INVALID_ARG;}
static esp_err_t wait_action(void *ctx,uint16_t tool,const eg_input_event_t *e)
{
    (void)ctx;eg_display_region_t region;
    if(tool==3&&e->kind==EG_INPUT_TAP&&eg_ui_render_run_control(&parent,&region)&&
        e->x>=region.x&&e->x-region.x<region.width&&e->y>=region.y&&e->y-region.y<region.height)
        return eg_keyboard_render_open(&renderer,&modal,&keyboard,&router,&request,&geometry);
    return ESP_OK;
}
static void reference(void)
{
    assert(!eg_reference_wait_value("",0)&&!eg_reference_wait_value("0",1)&&
        !eg_reference_wait_value("60001",5)&&!eg_reference_wait_value("999999",6)&&
        !eg_reference_wait_value("1x",2)&&eg_reference_wait_value("00001",5)==1);
    setup(320,240,EG_DISPLAY_RGB565,EG_KEYBOARD_TOUCH);
    assert(eg_keyboard_render_fits(&geometry));
    eg_keyboard_layout_request_t tiny=geometry;tiny.viewport.height=5;
    assert(!eg_keyboard_render_fits(&tiny));
    assert(!eg_ui_open(&ui,3));pump(0);eg_ui_render_actions(&parent,true);drain();
    eg_display_region_t run;assert(!eg_ui_render_run_control(&parent,&run));
    eg_ui_render_argument_action(&parent,3);drain();
    assert(eg_ui_render_run_control(&parent,&run));
    router.view=wait_action;
    seed("",false);request.maximum=5;request.initial_mode=EG_KEYBOARD_MODE_DIGITS_ONLY;
    request.validate=validate_wait;request.allow_empty=false;
    event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,0,run.x,run.y);
    event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,0,run.x,run.y);
    event(EG_INPUT_TOUCH,EG_INPUT_TAP,0,run.x,run.y);pump(3);drain();
    assert(modal.result==EG_KEYBOARD_MODAL_ACTIVE&&!parent.valid&&!invocations);
    tap(EG_KEYBOARD_KEY_ENTER,0);pump(3);assert(modal.last_error&&!invocations);drain();
    tap(EG_KEYBOARD_KEY_CHARACTER,'6');pump(3);drain();
    for(unsigned i=0;i<4;i++){tap(EG_KEYBOARD_KEY_CHARACTER,'0');pump(3);drain();}
    tap(EG_KEYBOARD_KEY_ENTER,0);pump(3);
    assert(modal.result==EG_KEYBOARD_MODAL_CONFIRMED&&!router.modal&&!invocations);
    for(unsigned i=0;i<6;i++)assert(!work[i]);
    assert(!strcmp(destination,"60000"));
    const eg_tool_argument_t arg={.type=EG_TOOL_VALUE_U32,.value.number=eg_reference_wait_value(destination,strlen(destination))};
    uint32_t token;assert(!eg_ui_launch(&ui,&arg,1,1,&token)&&token&&invocations==1);
    drain();assert(parent.valid);
    /* Cancellation never invokes the tool and removes modal ownership. */
    assert(eg_ui_render_run_control(&parent,&run));
    event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_DOWN,0,run.x,run.y);
    event(EG_INPUT_TOUCH,EG_INPUT_TOUCH_UP,0,run.x,run.y);
    event(EG_INPUT_TOUCH,EG_INPUT_TAP,0,run.x,run.y);pump(3);drain();
    click(2);pump(2);assert(modal.result==EG_KEYBOARD_MODAL_CANCELLED&&!router.modal&&invocations==1);
    assert(!strcmp(destination,"60000"));drain();
    cleanup();
}
int main(void){glyphs();sizes();incremental();focus_and_loss();masking();reference();return 0;}
