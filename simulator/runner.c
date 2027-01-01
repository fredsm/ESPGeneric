/* The desktop and display-free CI runner share the same adapters and event stream. */
#include "runner.h"
#include "eg_reference_tools.h"
#include "eg_memory.h"
#include "eg_gestures.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static double clock_us(void){
    LARGE_INTEGER f,t;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&t);
    return (double)t.QuadPart*1000000/f.QuadPart;
}
#else
#include <time.h>
static double clock_us(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1e6+t.tv_nsec/1000.;
}
#endif
eg_shell_t shell;
eg_shell_services_t device;
uint16_t *pixels;
unsigned psram;
unsigned long long transferred,packets;
static eg_ui_t ui;
static eg_input_t input;
static eg_ui_input_t router;
static eg_tools_t tools;
static eg_tool_slot_t bg;
static eg_display_t display;
static eg_ui_render_t parent;
static eg_keyboard_t keyboard;
static eg_keyboard_modal_t modal;
static eg_keyboard_render_t keys;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_touch_t touch;
static eg_gestures_t gestures;
static eg_touch_sample_t sample;
static eg_display_provider_t panel;
static eg_touch_provider_t glass;
static uint8_t scratch[EG_UI_RENDER_SCRATCH];
static uint64_t now,pressed;
static bool compare,fault,held,masked;
static unsigned active,failures;
static FILE *media;
static const char *routes[]={"home","favorites","status","tools","recent","quick","detail","options"};

void eg_memory_snapshot(eg_memory_info_t *m)
{
    m->internal=(eg_memory_pool_t){327680,device.pressure?8192:196608,8192,device.pressure?256:65536};
    size_t n=psram*1024u*1024u;
    m->psram=(eg_memory_pool_t){n,n/2,n/2,n/2};
}
static esp_err_t change(void *ctx,unsigned i)
{
    (void)ctx;
    if(i==SH_LIGHT || i==SH_VOLUME)device.value[i]=(device.value[i]+20)%120;
    else if(i==SH_TIMEOUT)device.value[i]=device.value[i]==30?60:30;
    else device.value[i]=!device.value[i];
    return ESP_OK;
}
void inject(unsigned k)
{
    switch(k){
        case 0:device.battery=(device.battery+10)%110;break;
        case 1:device.charging=!device.charging;break;
        case 2:change(NULL,SH_LIGHT);break;
        case 3:eg_shell_display(&shell,shell.sleeping);break;
        case 4:change(NULL,SH_WIFI);break;
        case 5:change(NULL,SH_BT);break;
        case 6:change(NULL,SH_GPS);break;
        case 7:
            if(media){fclose(media);media=NULL;}
            else {media=tmpfile();if(media)fputs("synthetic media",media);}
            device.value[SH_SD]=media!=NULL;
            break;
        case 8:device.pressure=!device.pressure;break;
        case 9:fault=true;break;
        case 10:demo_editor(false);break;
        case 11:demo_editor(true);break;
        default:return;
    }
    eg_shell_refresh(&shell);
    if(k==9)shell.dirty=UINT32_MAX;
}
static esp_err_t ok(void *c){(void)c;return ESP_OK;}
static esp_err_t read_touch(void *c,eg_touch_sample_t *v){(void)c;*v=sample;return ESP_OK;}
static esp_err_t receive(void *c,const eg_display_region_t *r,const void *data,size_t n)
{
    (void)c;
    if(fault){fault=false;failures++;return ESP_FAIL;}
    assert(r->x+r->width<=shell.w && r->y+r->height<=shell.h);
    const uint8_t *p=data;
    for(unsigned y=0;y<r->height;y++){
        uint16_t *dst=pixels+(y+r->y)*shell.w+r->x;
        if(panel.info.format==EG_DISPLAY_MONO1){
            for(unsigned x=0;x<r->width;x++)dst[x]=(p[x/8]&(128>>(x%8)))?65535:0;
            p+=(r->width+7)/8;
        }else{
            memcpy(dst,p,2*r->width);
            p+=2*r->width;
        }
    }
    assert(p==(const uint8_t*)data+n);
    packets++;transferred+=n;
    return ESP_OK;
}
static esp_err_t admit(void *c,uint8_t owner)
{
    (void)c;
    if(active&(1u<<owner))return ESP_ERR_INVALID_STATE;
    active|=1u<<owner;return ESP_OK;
}
static esp_err_t retire(void *c,uint8_t owner)
{
    (void)c;assert(active&(1u<<owner));active&=~(1u<<owner);return ESP_OK;
}
static void init(unsigned w,unsigned h)
{
    pixels=calloc(w*h,2);assert(pixels);
    device=(eg_shell_services_t){.battery=80,.history_limit=6,.change=change,
        .screens={SH_HOME,SH_FAVORITES,SH_STATUS},.screen_count=3,.button=1,.double_ms=300,.wall_clock=true,.minutes=8*60+42};
    for(int i=0;i<SH_CONTROLS;i++)device.value[i]=-1;
    for(int i=0;i<=SH_TIMEOUT;i++){
        device.value[i]=0;
        if(i!=SH_SD)device.writable|=1u<<i;
    }
    device.value[SH_WIFI]=1;device.value[SH_LIGHT]=80;device.value[SH_TIMEOUT]=30;
    panel=(eg_display_provider_t){.start=ok,.stop=ok,.write=receive,.info={w,h,w==128?EG_DISPLAY_MONO1:EG_DISPLAY_RGB565}};
    glass=(eg_touch_provider_t){ok,ok,read_touch,NULL,w,h};
    static const eg_tool_binding_t binding={.admit=admit,.retire=retire,.events=&events,
        .foreground_owner=16,.background_owner=17,.background=&bg};
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_DISPLAY|EG_CAP_UI|EG_CAP_INPUT|EG_CAP_KEYBOARD|EG_CAP_TOUCH));
    size_t n;const eg_tool_descriptor_t *d=eg_reference_tools(&n);
    assert(eg_tools_init(&tools,d,n,&caps) && !eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&display,&panel,&caps,&events) && !eg_input_init(&input,&caps,&events));
    assert(!eg_ui_init(&ui,&tools,&display) && !eg_ui_input_init(&router,&ui,&input,NULL,NULL,NULL));
    assert(!eg_keyboard_init(&keyboard,&caps,&events) && !eg_ui_render_init(&parent,&ui,&display));
    assert(!eg_touch_init(&touch,&glass,&caps,&events) && !eg_touch_start(&touch));
    assert(!eg_gestures_init(&gestures,&input,&touch));
    assert(!eg_display_start(&display) && !eg_ui_input_start(&router));
    eg_shell_init(&shell,&router,&keyboard,&modal,&keys,&device);
#ifdef EG_COMPARE
    if(compare)candidate_start();
#endif
}
static void shutdown_ui(void)
{
    if(router.modal)assert(!eg_keyboard_modal_close(&modal));
    if(active)assert(!eg_tools_cancel_run(&tools,shell.owned));
    assert(!active && !input.rejected);
    assert(!eg_gestures_shutdown(&gestures) && !eg_touch_shutdown(&touch));
    assert(!eg_ui_input_shutdown(&router) && !eg_keyboard_shutdown(&keyboard));
    assert(!eg_ui_shutdown(&ui) && !eg_input_shutdown(&input) && eg_tools_shutdown(&tools));
    assert(!eg_display_shutdown(&display));
    if(media)fclose(media);
#ifdef EG_COMPARE
    if(compare)candidate_stop();
#endif
    free(pixels);
}
void demo_editor(bool sensitive)
{
    static char work[33],dest[33];
    if(router.modal||shell.locked||shell.sleeping)return;
    masked=sensitive;
    eg_keyboard_request_t req={.workspace=work,.destination=dest,.workspace_capacity=33,
        .destination_capacity=33,.maximum=32,.allow_empty=true,.sensitive=sensitive};
    eg_keyboard_layout_request_t view={.viewport={.width=shell.w,.height=shell.h},
        .font_width=6,.font_height=8,.input_methods=EG_KEYBOARD_TOUCH};
    if(eg_keyboard_render_open(&keys,&modal,&keyboard,&router,&req,&view))masked=false;
}
static void pump(void)
{
    uint8_t n;
    eg_shell_update(&shell,now);
    assert(!eg_ui_input_pump(&router,EG_INPUT_CAPACITY,&n));
    if(!router.modal && !shell.editing && modal.result>=EG_KEYBOARD_MODAL_CONFIRMED){
        masked=false;modal.result=EG_KEYBOARD_MODAL_IDLE;shell.dirty=UINT32_MAX;eg_shell_refresh(&shell);
    }
    if(eg_tools_next_due(&tools)<=now)assert(!eg_tools_pump(&tools,now));
    eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    eg_shell_update(&shell,now);
}
void advance(unsigned ms)
{
    now+=(uint64_t)ms*1000;
    device.minutes=(522+now/60000000)%1440;
    if(pressed && now>=pressed && now-pressed>=650000 && !held){
        held=true;
        assert(!eg_input_submit(&input,&(eg_input_event_t){.source=EG_INPUT_BUTTON,.kind=EG_INPUT_LONG_PRESS,.value=1}));
    }
    assert(!eg_gestures_poll(&gestures,(uint32_t)(now/1000)));
    pump();
}
void button(bool down)
{
    pressed=down?now+1:0;held=false;
    assert(!eg_input_submit(&input,&(eg_input_event_t){.source=EG_INPUT_BUTTON,.kind=down?EG_INPUT_PRESS:EG_INPUT_RELEASE,.value=1}));
    pump();
}
void pointer(bool down,int x,int y)
{
    sample=down?(eg_touch_sample_t){x,y,true}:(eg_touch_sample_t){0};
    advance(0);
}
void cancel_contact(void)
{
    sample=(eg_touch_sample_t){0};
    assert(!eg_gestures_cancel(&gestures));
    shell.key=0;pressed=0;held=false;
    pump();
}
void paint(void)
{
    if(!router.modal && !shell.dirty)return;
    bool pending;
    unsigned count=0;
    do{
        esp_err_t e=ESP_OK;
        pending=false;
        if(router.modal)e=eg_keyboard_render_step(&keys,&modal,&parent,0,16,scratch,sizeof(scratch),&pending);
#ifdef EG_COMPARE
        else if(compare){candidate_draw(&display);shell.dirty=0;}
#endif
        else e=eg_shell_packet(&shell,&display,scratch,device.pressure?128:sizeof(scratch),&pending);
        if(e){
            assert(failures && !eg_display_stop(&display) && !eg_display_start(&display));
            shell.dirty=UINT32_MAX;eg_shell_refresh(&shell);pending=true;
        }
        assert(++count<50000);
    }while(pending);
}
void snapshot(const char *path)
{
    if(masked)return;
    FILE *file=fopen(path,"wb");assert(file);
    fprintf(file,"P6\n%u %u\n255\n",shell.w,shell.h);
    for(unsigned i=0;i<(unsigned)shell.w*shell.h;i++){
        unsigned c=pixels[i];
        fputc((c>>11)*255/31,file);fputc((c>>5&63)*255/63,file);fputc((c&31)*255/31,file);
    }
    fclose(file);
}

static void drag(int x,int y,int tx,int ty,unsigned duration)
{
    pointer(true,x,y);
    while(duration>100){advance(100);duration-=100;}
    advance(duration);pointer(true,tx,ty);pointer(false,0,0);
}
static void tap(unsigned action,bool hold)
{
    for(unsigned i=1;i<shell.count;i++){
        eg_shell_cell_t *c=shell.cells+i;
        if(c->action==action){
            int x=c->box.x+c->box.width/2,y=c->box.y+c->box.height/2;
            drag(x,y,x,y,hold?700:32);return;
        }
    }
    fprintf(stderr,"Missing action %u in %s\n",action,routes[shell.route]);abort();
}
static void type_key(char ch)
{
    for(unsigned i=0;i<modal.count;i++){
        eg_keyboard_key_t k;
        assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,i,&k));
        if((ch=='!' && k.action==EG_KEYBOARD_KEY_ENTER) ||
           (ch!='!' && k.action==EG_KEYBOARD_KEY_CHARACTER && k.character==ch)){
            int x=k.rect.x+k.rect.width/2,y=k.rect.y+k.rect.height/2;
            drag(x,y,x,y,25);return;
        }
    }
    fprintf(stderr,"Missing key in modal\n");abort();
}
static void swipe(char dir)
{
    int x=shell.w/2,y=shell.h/2;
    drag(x,y,dir=='l'?1:dir=='r'?shell.w-2:x,dir=='u'?1:dir=='d'?shell.h-2:y,80);
}
static void click(unsigned ms){button(true);advance(ms);button(false);}
static void boundaries(void)
{
    pointer(true,shell.w*3/4,shell.h-5);
    cancel_contact();advance(30);
    assert(!shell.contact && shell.route==SH_HOME);
    swipe('l');device.screen_count=1;advance(1);
    assert(shell.route==SH_HOME);
    device.screen_count=3;
    swipe('d');
    while(shell.page+1<shell.pages)tap(SH_NEXT,false);
    tap(SH_LOCK,false);click(35);advance(350);swipe('u');
    assert(shell.locked && shell.route==SH_QUICK);
    tap(SH_LOCK,true);assert(!shell.locked);
    swipe('u');
    device.private_tools=1;
    swipe('u');tap(SH_TOOL,false);
    assert(!shell.sequence && !shell.hits[0]);
    swipe('d');assert(shell.route==SH_DETAIL);
    drag(shell.w/2,1,shell.w/2,shell.h-2,80);assert(shell.route==SH_QUICK);
    swipe('u');assert(shell.route==SH_DETAIL);
    drag(1,shell.h/2,shell.w-2,shell.h/2,80);assert(shell.route==SH_TOOLS);
    swipe('d');assert(shell.route==SH_HOME);
    device.private_tools=0;
}
static void stress(unsigned cycles)
{
    boundaries();
    unsigned count=0;
    for(unsigned i=0;i<cycles;i++){
        swipe('l');assert(shell.route==SH_FAVORITES);
        swipe('r');assert(shell.route==SH_HOME);
        swipe('d');assert(shell.route==SH_QUICK);
        tap(SH_CONTROL+SH_WIFI,false);assert(device.value[SH_WIFI]==(int)(i%2));
        swipe('u');assert(shell.route==SH_HOME);
        swipe('u');assert(shell.route==SH_TOOLS);
        tap(SH_TOOL,false);assert(ui.current==1);
        tap(SH_RUN,false);assert(!active);
        eg_tool_status_t result;assert(eg_ui_current_run(&ui,&result) && result.state==EG_TOOL_COMPLETED);
        tap(SH_BACK,false);assert(shell.route==SH_TOOLS);
        swipe('d');assert(shell.route==SH_HOME);
        if(i%10==0){inject(8);paint();}
        if(i%50==0){
            click(35);advance(100);click(35);assert(shell.sleeping);
            click(20);advance(500);assert(!shell.sleeping && shell.route==SH_HOME);
            click(35);advance(320);assert(shell.route==SH_RECENT);
            click(700);assert(shell.route==SH_HOME);
        }
        count+=10;
    }
    assert(shell.sequence==cycles && !shell.depth && !active && !input.rejected);
    printf("stress=%u launches=%u drops=%u owners=%u\n",count,shell.sequence,input.rejected,active);
}
static void replay(const char *name)
{
    FILE *script=fopen(name,"r");assert(script);
    char line[160],op[32],arg[96];
    unsigned step=0;
    while(fgets(line,sizeof(line),script)){
        arg[0]=0;
        if(sscanf(line,"%31s %95s",op,arg)<1 || op[0]=='#')continue;
        unsigned n=(unsigned)atoi(arg);
        double start=clock_us();
        unsigned long long before=transferred;
        if(!strcmp(op,"tap"))tap(n,false);
        else if(!strcmp(op,"hold"))tap(n,true);
        else if(!strcmp(op,"swipe"))swipe(*arg);
        else if(!strcmp(op,"key"))type_key(*arg);
        else if(!strcmp(op,"click"))click(n);
        else if(!strcmp(op,"tick"))advance(n);
        else if(!strcmp(op,"inject"))inject(n);
        else if(!strcmp(op,"expect"))assert(!strcmp(arg,router.modal?"keyboard":routes[shell.route]));
        else if(!strcmp(op,"save")){
            assert(!strstr(arg,"..") && !strpbrk(arg,"/\\:"));
            snapshot(arg);
        }else if(!strcmp(op,"cancel")){assert(!eg_keyboard_modal_close(&modal));pump();}
        else if(!strcmp(op,"redraw")){shell.dirty=UINT32_MAX;eg_shell_refresh(&shell);}
        else abort();
        paint();
        printf("%u,%s,%s,%llu,%.2f\n",++step,op,router.modal?"keyboard":routes[shell.route],transferred-before,clock_us()-start);
    }
    fclose(script);
}
int main(int argc,char **argv)
{
    unsigned w=480,h=800,cycles=0;psram=32;
    const char *file=NULL;bool smoke=false;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--size") && i+1<argc){if(sscanf(argv[++i],"%ux%u",&w,&h)!=2)return 2;}
        else if(!strcmp(argv[i],"--psram") && i+1<argc)psram=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--replay") && i+1<argc)file=argv[++i];
        else if(!strcmp(argv[i],"--stress") && i+1<argc)cycles=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--lvgl"))compare=true;
        else if(!strcmp(argv[i],"--smoke"))smoke=true;
        else return 2;
    }
    if(w<128 || h<64 || w>1024 || h>1024 || psram>32 || (compare && (w<228 || h<200)))return 2;
#ifndef EG_COMPARE
    if(compare)return 2;
#endif
    init(w,h);
    printf("geometry=%ux%u psram_mib=%u shell=%zu scratch=%zu\n",w,h,psram,sizeof(shell),sizeof(scratch));
    paint();
    if(cycles)stress(cycles);
    if(file)replay(file);
    else if(!cycles){
#ifdef EG_DESKTOP
        desktop(smoke);
#else
        (void)smoke;return 2;
#endif
    }
    shutdown_ui();
    printf("packets=%llu bytes=%llu faults=%u\n",packets,transferred,failures);
    return 0;
}
