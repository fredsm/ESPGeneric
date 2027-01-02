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
/* Never leave an unattended replay waiting at a Windows assertion dialog. */
#undef assert
#define assert(expr) do { if(!(expr)){fprintf(stderr,"line %d: %s\n",__LINE__,#expr);exit(3);} } while(0)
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
static const char *catima_file;
static const char *routes[]={"home","favorites","status","tools","recent","quick","detail","options","manage"};
#include "manager_host.inc"
#include "eg_lock.h"
#include "eg_wallet.h"
#include "eg_vault.h"
#include "private_host.inc"
#include "volumes.inc"
#include "gps_host.inc"
#include "gps_provider.inc"
static size_t sim_grant(bool low){return low?64:psram?512:128;}

void eg_memory_snapshot(eg_memory_info_t *m)
{
    m->internal=(eg_memory_pool_t){327680,device.pressure?8192:196608,8192,device.pressure?256:65536};
    size_t n=psram*1024u*1024u;
    m->psram=(eg_memory_pool_t){n,n/2,n/2,n/2};
}
static unsigned media19;
static esp_err_t change(void *ctx,unsigned i)
{
    (void)ctx;
    if(i==SH_PANEL && panel_running()){panel_local(device.value[i]?10:3);return ESP_OK;}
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
        case 6:gps_scenario(eg_gps.scenario+1);break;
        case 7:
            media19++;
            if(media){
                eg_inspector_stop(&inspector);
                if(eg_storage_status(&volumes,2)->state==EG_VOLUME_MOUNTED)eg_storage_unmount(&volumes,2);
                disks[1].online=false;
                fclose(media);media=NULL;
            }
            else {media=tmpfile();if(media)fputs("synthetic media",media);}
            if(media){seed_disk(1);assert(!eg_storage_mount(&volumes,2,true));}
            device.value[SH_SD]=media!=NULL;
            break;
        case 8:
            device.pressure=!device.pressure;
            inspector.reason=device.pressure?3:0;
            if(!device.pressure)inspector.recoveries++;
            break;
        case 9:fault=true;break;
        case 10:demo_editor(false);break;
        case 11:demo_editor(true);break;
        case 12:write_fault=!write_fault;break;
        case 13:corrupt=!corrupt;break;
        case 14:quota=quota==512?8:512;break;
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
    device.value[SH_POWER]=0;device.writable|=1u<<SH_POWER;
    device.value[SH_WIFI]=1;device.value[SH_LIGHT]=80;device.value[SH_TIMEOUT]=30;
    panel=(eg_display_provider_t){.start=ok,.stop=ok,.write=receive,.info={w,h,w==128?EG_DISPLAY_MONO1:EG_DISPLAY_RGB565}};
    glass=(eg_touch_provider_t){ok,ok,read_touch,NULL,w,h};
    static const eg_tool_binding_t binding={.admit=admit,.retire=retire,.events=&events,
        .enabled=policy,.policy_revision=&managers.revision,.foreground_owner=16,.background_owner=17,.background=&bg};
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_STORAGE|EG_CAP_TOOLS|EG_CAP_DISPLAY|EG_CAP_UI|EG_CAP_INPUT|EG_CAP_KEYBOARD|EG_CAP_TOUCH));
    size_t n;const eg_tool_descriptor_t *d=eg_reference_tools(&n);
    assert(eg_tools_init(&tools,d,n,&caps));
    const eg_addon_descriptor_t *groups=eg_reference_addons(&n);
    assert(!eg_addons_init(&addons,&tools,&preferences,groups,n));
    eg_gps.store=sim_gps_store;eg_gps.fetch=external_fixture;eg_gps.scene=gps_scenario;eg_gps.power=sim_gps_power;eg_gps.read=sim_gps_read;eg_gps.simulated=true;
    eg_gps.clock_us=sim_clock_us;eg_gps.assist=sim_assist;eg_gps.tx_mga=true;
    eg_gps.device="Simulator";
    setup_disks();
    if(catima_file){
        FILE *f=fopen(catima_file,"rb");
        if(!f)exit(2);
        node_t *entry=add_node(disks,"User/catima.csv",false);
        if(!entry)exit(2);
        entry->n=fread(entry->bytes,1,32769,f);
        if(entry->n>32768 || ferror(f))exit(2);
        fclose(f);
    }
    inspector=(eg_inspector_t){.fs=&volumes,.events=&events,.installed=psram,.enabled=psram,.exchange=1,
        .transfer_min=64,.transfer_max=512,.percent=psram?13:3,.grant=sim_grant,
        .monitored=true,.tracked={32768,0},.owners={2,0},
        .build="Desktop fixture",.reset=1,.stack=3072,.log={1,6,2,{4,5}}};
    device.inspector=&inspector;
    assert(eg_events_subscribe(&events,EG_EVENT_ANY,eg_inspector_event,&inspector));
    load_managers();
    assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&display,&panel,&caps,&events) && !eg_input_init(&input,&caps,&events));
    assert(!eg_ui_init(&ui,&tools,&display) && !eg_ui_input_init(&router,&ui,&input,NULL,NULL,NULL));
    assert(!eg_keyboard_init(&keyboard,&caps,&events) && !eg_ui_render_init(&parent,&ui,&display));
    assert(!eg_touch_init(&touch,&glass,&caps,&events) && !eg_touch_start(&touch));
    assert(!eg_gestures_init(&gestures,&input,&touch));
    assert(!eg_display_start(&display) && !eg_ui_input_start(&router));
    eg_lock_init(private_io,psram?psram*1048576u:245760u);
    eg_shell_init(&shell,&router,&keyboard,&modal,&keys,&device);
#ifdef EG_COMPARE
    if(compare)candidate_start();
#endif
}
static void shutdown_ui(void)
{
    eg_shell_secure_stop(&shell);
    if(router.modal)assert(!eg_keyboard_modal_close(&modal));
    if(active)assert(!eg_tools_cancel_run(&tools,shell.owned));
    assert(!active && !input.rejected);
    assert(!eg_gestures_shutdown(&gestures) && !eg_touch_shutdown(&touch));
    assert(!eg_ui_input_shutdown(&router) && !eg_keyboard_shutdown(&keyboard));
    assert(!eg_ui_shutdown(&ui) && !eg_input_shutdown(&input) && eg_tools_shutdown(&tools));
    assert(!eg_display_shutdown(&display));
    if(eg_gps.shutdown && !eg_gps.dirty)assert(!eg_gps.shutdown());
    if(eg_gps.release_map)eg_gps.release_map();
    eg_gps_off();assert(starts==stops);
    eg_inspector_stop(&inspector);
    assert(!eg_storage_shutdown(&volumes));
    if(media)fclose(media);
#ifdef EG_COMPARE
    if(compare)candidate_stop();
#endif
    free(pixels);
}
void demo_editor(bool sensitive)
{
    static char work[33],dest[33];
    if(router.modal||shell.locked||shell.sleeping||eg_shell_private(&shell))return;
    masked=sensitive;
    eg_keyboard_request_t req={.workspace=work,.destination=dest,.workspace_capacity=33,
        .destination_capacity=33,.maximum=32,.allow_empty=true,.sensitive=sensitive};
    eg_keyboard_layout_request_t view={.viewport={.width=shell.w,.height=shell.h},
        .font_width=6,.font_height=8,.min_key_height=shell.h<100?13:0,.input_methods=EG_KEYBOARD_TOUCH};
    if(eg_keyboard_render_open(&keys,&modal,&keyboard,&router,&req,&view))masked=false;
}
static void pump(void)
{
    uint8_t n;
    eg_shell_update(&shell,now);
    assert(!eg_ui_input_pump(&router,EG_INPUT_CAPACITY,&n));
    if(!router.modal && !shell.editing && !shell.naming && modal.result>=EG_KEYBOARD_MODAL_CONFIRMED){
        masked=false;modal.result=EG_KEYBOARD_MODAL_IDLE;shell.dirty=UINT32_MAX;eg_shell_refresh(&shell);
    }
    if(eg_tools_next_due(&tools)<=now)assert(!eg_tools_pump(&tools,now));
    eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    eg_shell_update(&shell,now);
}
void advance(unsigned ms)
{
    while(ms>100 && eg_gps.clients){now+=100000;ms-=100;eg_gps_poll(now);}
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
        /* GPS_MAP_VIEW (24) and GPS_SKY (33) use the packet canvas. */
        else if(compare && !eg_shell_private(&shell) && !(shell.route==SH_MANAGE && (managers.view==24 || managers.view==33) && !shell.page)){candidate_draw(&display);shell.dirty=0;}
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
    if(masked || eg_shell_private(&shell))return;
    paint();
    if(masked || eg_shell_private(&shell))return;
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
static void type_key_action(char ch,int action)
{
    for(unsigned i=0;i<modal.count;i++){
        eg_keyboard_key_t k;
        assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,i,&k));
        if(action==(int)k.action && (action!=EG_KEYBOARD_KEY_CHARACTER || k.character==ch)){
            int x=k.rect.x+k.rect.width/2,y=k.rect.y+k.rect.height/2;
            drag(x,y,x,y,25);return;
        }
    }
    fprintf(stderr,"Missing action %d char %d mode %d page %d\n",action,ch,modal.mode,modal.page);
    abort();
}
static void type_key(char ch)
{
    type_key_action(ch,ch=='!'?EG_KEYBOARD_KEY_ENTER:EG_KEYBOARD_KEY_CHARACTER);
}
static void swipe(char dir)
{
    int x=shell.w/2,y=shell.h/2;
    drag(x,y,dir=='l'?1:dir=='r'?shell.w-2:x,dir=='u'?1:dir=='d'?shell.h-2:y,80);
}
static void click(unsigned ms){button(true);advance(ms);button(false);}
/* Route the same normalized contacts through every page, including mono. */
static void pick(unsigned action)
{
    for(unsigned j=0;j<shell.pages;j++){
        for(unsigned i=1;i<shell.count;i++)if(shell.cells[i].action==action){
            tap(action,false);return;
        }
        if(shell.pages>1)tap(SH_NEXT,false);
    }
    fprintf(stderr,"Action %u unavailable in manager %u\n",action,managers.view);
    abort();
}
static void manager_test(void)
{
    assert(!active && !input.rejected);
    eg_tool_argument_t duration={.type=EG_TOOL_VALUE_U32,.value.number=1000};
    eg_tool_request_t request={.id=EG_REF_WAIT,.arguments=&duration,.argument_count=1,.background=true};
    uint32_t token;
    assert(!eg_tools_invoke(&tools,&request,now,&token));
    eg_managers_begin(&managers,MG_BUNDLES);
    managers.draft.bundles|=2;
    assert(eg_managers_commit(&managers,managers.expected,true)==ESP_ERR_INVALID_STATE);
    eg_managers_cancel(&managers);
    eg_managers_begin(&managers,MG_POLICY);
    assert(eg_managers_toggle(&managers,EG_REF_WAIT));
    assert(eg_managers_commit(&managers,managers.expected,true)==ESP_ERR_INVALID_STATE);
    eg_managers_cancel(&managers);
    assert(eg_manager_busy(&managers,EG_REF_WAIT) && !eg_tools_cancel_run(&tools,token));
    eg_managers_begin(&managers,MG_LAYOUT);
    managers.draft.layout.screens[1]=0;
    assert(eg_managers_commit(&managers,managers.expected,true)==ESP_ERR_INVALID_ARG);
    eg_managers_cancel(&managers);
    eg_managers_begin(&managers,MG_BUNDLES);
    managers.draft.bundles|=UINT32_C(1)<<31;
    assert(eg_managers_commit(&managers,managers.expected,true)==ESP_ERR_INVALID_STATE);
    eg_managers_cancel(&managers);
    for(unsigned id=1;id<=3;id++){
        eg_managers_begin(&managers,MG_LAYOUT);
        eg_manager_entry(&managers.draft.layout,id,true)->flags=MG_HIDE;
        assert(!eg_managers_commit(&managers,managers.expected,false));
    }
    advance(1);swipe('u');tap(15,false);assert(shell.route==SH_MANAGE);
    tap(SH_TOP,false);assert(shell.route==SH_HOME);
    eg_managers_begin(&managers,MG_LAYOUT);eg_managers_reset(&managers);
    assert(!eg_managers_commit(&managers,managers.expected,false));
    advance(1);
    unsigned old=managers.revision;
    eg_managers_begin(&managers,MG_POLICY);
    assert(eg_managers_toggle(&managers,1));
    assert(eg_managers_commit(&managers,old+1,true)==ESP_ERR_INVALID_STATE);
    write_fault=true;
    assert(eg_managers_commit(&managers,old,true));
    write_fault=false;
    assert(managers.revision==old && policy(NULL,1));
    quota=8;assert(eg_managers_commit(&managers,old,true)==ESP_ERR_NO_MEM);
    quota=512;assert(!eg_managers_commit(&managers,old,true));
    assert(eg_tools_availability(&tools,1)==EG_TOOL_DISABLED);
    uint32_t denied=0;
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=1},now,&denied)!=ESP_OK && !denied);
    eg_managers_begin(&managers,MG_BUNDLES);
    managers.draft.bundles=1;
    assert(!eg_managers_commit(&managers,managers.revision,true));
    assert(!policy(NULL,2));
    eg_managers_begin(&managers,MG_BUNDLES);
    managers.draft.bundles=0;
    assert(!eg_managers_commit(&managers,managers.revision,true));
    assert(!policy(NULL,1) && policy(NULL,2));
    eg_managers_begin(&managers,MG_POLICY);
    assert(eg_managers_toggle(&managers,1));
    assert(!eg_managers_commit(&managers,managers.revision,true));
    eg_managers_begin(&managers,MG_LAYOUT);
    eg_manager_entry(&managers.draft.layout,1,true)->flags=MG_HIDE;
    assert(!eg_managers_commit(&managers,managers.revision,true));
    assert(eg_tools_availability(&tools,1)==EG_TOOL_READY);
    load_managers();
    assert(eg_manager_entry(&managers.live.layout,1,false)->flags==MG_HIDE);
    eg_managers_begin(&managers,MG_LAYOUT);
    eg_managers_reset(&managers);
    assert(!eg_managers_commit(&managers,managers.revision,true));
    corrupt=true;assert(eg_managers_inspect(&managers));corrupt=false;
    assert(!eg_managers_inspect(&managers));
    managers.expected=managers.revision;
    assert(!eg_managers_package(&managers,MG_INSTALL));
    assert(!eg_managers_inspect(&managers));
    managers.expected=managers.revision;
    write_fault=true;assert(eg_managers_package(&managers,MG_INSTALL));write_fault=false;
    load_managers();assert(managers.live.package.active.version==1);
    assert(!eg_managers_inspect(&managers));
    managers.expected=managers.revision;
    assert(!eg_managers_package(&managers,MG_INSTALL));
    assert(managers.live.package.active.version==2);
    managers.expected=managers.revision;
    assert(!eg_managers_package(&managers,MG_ROLLBACK));
    assert(managers.live.package.active.version==1);
    managers.expected=managers.revision;
    assert(!eg_managers_package(&managers,MG_REMOVE));
    load_managers();assert(!managers.live.package.active.version);
    advance(1);
    for(unsigned i=0;i<500;i++){
        swipe('u');tap(15,false);pick(128);pick(155);pick(140);
        assert(shell.list==(bool)((i+1)%2));
        pick(130);pick(181);pick(140);assert(eg_managers_disabled(&managers.live.policy,1)==!(i%2));
        pick(131);pick(184);pick(140);assert(policy(NULL,2)==(bool)(i%2) && policy(NULL,1)==(bool)(i%2));
        pick(129);pick(134);pick(174);pick(140);tap(SH_BACK,false);
        tap(SH_BACK,false);swipe('d');assert(shell.route==SH_HOME);
        inject(8);advance(1);inject(8);advance(1);
        if(i%10==0)paint();
    }
    assert(!active && !input.rejected && !shell.depth);
    printf("manager_actions=10000 drops=0 owners=0\n");
}

static void boundaries(void)
{
    pointer(true,shell.w*3/4,shell.h-5);
    cancel_contact();advance(30);
    assert(!shell.contact && shell.route==SH_HOME);
    swipe('l');device.screen_count=1;advance(1);
    assert(shell.route==SH_HOME);
    device.screen_count=3;
    swipe('d');
    pick(SH_LOCK);click(35);advance(350);swipe('u');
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
    uint32_t seed=0x20a20u;
    for(unsigned i=0;i<cycles;i++){
        /* Vary input cadence reproducibly across packet and LVGL runs. */
        seed=seed*1664525u+1013904223u;
        advance(1u+(seed>>26));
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
#include "inspector_test.inc"
/* Exercise the shared file owner and shell while the GPS logger is active.
 * Connection events represent host traffic, with no device or network I/O. */
static void yield_auth(void){
#ifdef _WIN32
    Sleep(1);
#else
    struct timespec nap={0,1000000};
    nanosleep(&nap,NULL);
#endif
}
static void gps_workload(bool secure)
{
    gps_scenario(2);inject(7);
    swipe('u');pick(69);pick(85);
    pick(100);pick(100);pick(100); /* 5 -> 15 -> 30 -> 1 second */
    pick(97);advance(1200);
    assert(eg_gps.clients==GPS_LOG && eg_gps.saved>0 && eg_gps.interval==1);
    eg_shell_home(&shell);swipe('u');pick(68);select_sample(false);
    assert(inspector.stage);inject(8);
    tap(2,false);swipe('u');pick(69);pick(82);
    unsigned steps=0,peak=0,rx=eg_gps.received,tx=generated_bytes,drops=input.rejected;
    size_t min_free=SIZE_MAX,min_block=SIZE_MAX;
    double copy_start=clock_us(),copy_us=0,max_pan=0;
    uint64_t bytes=transferred;
    double start=clock_us();
    double max_lock=0;
    unsigned locks=0,overlap=0;
    if(secure)assert(!persist && !eg_lock.book[0].configured && !eg_lock.book[1].configured);
    while(inspector.stage || steps<140){
        assert(++steps<450);
        if(secure && steps%20==1){
            char csv[]="version,2\nstore,cardid,barcodetype,note\nDemo,12345,QR_CODE,test\n";
            eg_record_t card={0};
            unsigned skipped=0;
            assert(eg_catima(csv,&card,1,&skipped)==1 && !skipped);
            assert(!eg_auth_start(1,steps==1?EG_CREATE:EG_OPEN,"synthetic simulator",NULL,steps*50000u));
            eg_wipe(&card,sizeof card);
        }
        if(secure && (steps%20==19 || steps==69) && eg_auth_pending()){
            int result=EG_BUSY;
            while(!eg_auth_poll(steps*50000u,&result)){
                assert(clock_us()-start<30000000.0);
                yield_auth();advance(1);
            }
            assert(!result);
            eg_permit();
            double before=clock_us();
            eg_lock_all();
            double elapsed=clock_us()-before;
            if(elapsed>max_lock)max_lock=elapsed;
            assert(!eg_lock.permitted && !eg_lock.book[1].rows);
            locks++;
        }
        assert(eg_events_post(&events,(eg_event_t){.type=EG_EVENT_CONNECTION_STATE,.detail=steps%2}));
        if(!(steps%8))inject(4);
        if(steps==34)inject(8);
        if(!(steps%20)){
            double begin=clock_us();
            pick(108);paint();
            double latency=clock_us()-begin;
            if(latency>max_pan)max_pan=latency;
        }
        if(steps==60 || steps==70)inject(3);
        advance(50);
        if(secure && eg_auth_pending())overlap++;
        if(!inspector.stage && !copy_us)copy_us=clock_us()-copy_start;
        eg_memory_info_t memory;
        eg_memory_snapshot(&memory);
        if(memory.internal.free<min_free)min_free=memory.internal.free;
        if(memory.internal.largest_free<min_block)min_block=memory.internal.largest_free;
        unsigned pending=eg_gps.count-eg_gps.saved;
        if(pending>peak)peak=pending;
    }
    advance(200);
    node_t *a=lookup(disks,"User/sample.bin"),*b=lookup(disks+1,"User/sample.bin");
    assert(a && b && a->n==8192 && b->n==a->n && !memcmp(a->bytes,b->bytes,a->n));
    assert(peak && eg_gps.count>=7 && eg_gps.saved==eg_gps.count && !eg_gps.paused && !eg_gps.gaps);
    assert(!eg_fs_owner_has_handles(&volumes,IX_OWNER));
    tap(1,false);pick(85);pick(99);
    assert(!eg_gps.clients && starts==stops);
    assert(generated_bytes!=tx && generated_bytes-tx==eg_gps.received-rx && input.rejected==drops);
    if(secure){
        assert(locks==7 && overlap>=100 && !eg_private_committed());
        printf("Private cycles=%u max_lock_us=%.1f peak_bytes=%u overlap=%u\n",locks,max_lock,eg_lock.peak,overlap);
    }
    printf("GPS host rx=%u lost=0 input_drops=0 max_pan_us=%.1f copy_KiB_s=%.1f gps_bytes=%zu model_min_free=%zu model_min_block=%zu\n",
        generated_bytes-tx,max_pan,copy_us>0?8000000.0/copy_us:0.0,sizeof(eg_gps),min_free,min_block);
    printf("GPS concurrent bytes=8192 steps=%u samples=%u peak_pending=%u display_bytes=%llu elapsed_us=%.1f gaps=0\n",
        steps,eg_gps.saved,peak,(unsigned long long)(transferred-bytes),clock_us()-start);
}
static bool fixture_read(void *data,uint64_t offset,void *out,size_t length)
{
    if(offset>sizeof fixture_archive || length>sizeof fixture_archive-offset)return false;
    memcpy(out,(const uint8_t*)data+offset,length);return true;
}
static void geo_contracts(void)
{
    geo_cache_t cache={.limit=32768};
    unsigned x=atoi(TILE_X),y=atoi(TILE_Y);
    uint8_t bytes[sizeof fixture_archive];
    memcpy(bytes,fixture_archive,sizeof bytes);
    assert(eg_geo_load(&cache,fixture_read,bytes,sizeof bytes,true,16,x,y));
    uint8_t *original=cache.tile.pixels;
    size_t retained=cache.used;
    bytes[97]=2;
    assert(!eg_geo_load(&cache,fixture_read,bytes,sizeof bytes,true,16,x,y));
    bytes[97]=1;bytes[15]=255;
    assert(!eg_geo_load(&cache,fixture_read,bytes,sizeof bytes,true,16,x,y));
    bytes[15]=0;
    assert(!eg_geo_load(&cache,fixture_read,bytes,sizeof bytes-1,true,16,x,y));
    assert(!eg_geo_load(&cache,fixture_read,bytes,sizeof bytes,true,16,x+1,y));
    cache.limit=retained;
    assert(!eg_geo_load(&cache,fixture_read,bytes,sizeof bytes,true,16,x,y));
    assert(cache.denied && cache.tile.pixels==original && cache.used==retained);
    eg_geo_clear(&cache);assert(!cache.used);
    uint8_t bad[sizeof fixture_prediction];
    memcpy(bad,fixture_prediction,sizeof bad);bad[15]^=1;
    assert(!eg_geo_prediction(bad,sizeof bad,2027,1,1));
    assert(!eg_geo_prediction(fixture_prediction,sizeof bad,2027,1,2));
    assert(!eg_geo_database(fixture_database,sizeof fixture_database,17,1798761600,1799061600,17));
    assert(!eg_geo_ack(fixture_prediction,sizeof bad,fixture_restore_ack,sizeof fixture_restore_ack));
    printf("Map rollback, cache release and assistance validation passed peak=%u\n",(unsigned)cache.peak);
}
#include "symbol_test.inc"
#include "security_test.inc"
static void replay(const char *name)
{
    FILE *script=fopen(name,"r");assert(script);
    char line[160],op[32],arg[96];
    unsigned step=0;
    while(fgets(line,sizeof(line),script)){
        fflush(stdout);arg[0]=0;
        if(sscanf(line,"%31s %95s",op,arg)<1 || op[0]=='#')continue;
        unsigned n=(unsigned)atoi(arg);
        double start=clock_us();
        unsigned long long before=transferred;
        if(!strcmp(op,"blocked"))assert(!policy(NULL,n));
        else if(!strcmp(op,"allowed"))assert(policy(NULL,n));
        else if(!strcmp(op,"light"))assert(device.value[SH_LIGHT]==(int)n);
        else if(!strcmp(op,"version"))assert(managers.live.package.active.version==n);
        else if(!strcmp(op,"sleep"))assert(shell.sleeping==!!n);
        else if(!strcmp(op,"list"))assert(shell.list==!!n);
        else if(!strcmp(op,"profile"))assert(!strcmp(managers.live.profiles.slot[0].name,arg));
        else if(!strcmp(op,"inspector"))inspector_test();
        else if(!strcmp(op,"seedcards")){
            const char *csv="version,2\nstore,cardid,barcodetype,note\n\"Library, One\",12345,QR_CODE,\"demo\ncard\"\nLibrary,333,CODE_128,test\n";
            seed_file("User/catima.csv",csv,strlen(csv));
        }
        else if(!strcmp(op,"seedvault"))seed_file("User/vault-in.bin","fixture",7);
        else if(!strcmp(op,"exported")){
            node_t *data=lookup(disks,"User/vault-out.bin");
            assert(data && data->n==7 && !memcmp(data->bytes,"fixture",7));
            assert(!lookup(disks,"User/.egprivate.tmp"));
        }
        else if(!strcmp(op,"backupfault"))backup_fault=n;
        else if(!strcmp(op,"unpublished")){
            assert(!backup_fault && !lookup(disks+1,"User/vault.egb"));
            assert(!lookup(disks+1,"User/.eg-vault-0.part") && !eg_fs_owner_has_handles(&volumes,IX_OWNER));
        }
        else if(!strcmp(op,"orphan")){
            node_t *stale=add_node(disks+1,"User/.eg-vault-0.part",false);
            assert(stale);stale->n=5;
        }
        else if(!strcmp(op,"checkbackup")){
            node_t *copy=lookup(disks+1,"User/vault.egb");
            assert(copy && copy->n==private_fake[1].n && !memcmp(copy->bytes,private_fake[1].data,copy->n));
            assert(lookup(disks+1,"User/.eg-vault-0.part") && !lookup(disks+1,"User/.eg-vault-1.part"));
        }
        else if(!strcmp(op,"contracts18"))security_contracts();
        else if(!strcmp(op,"symbols18"))test_symbols();
        else if(!strcmp(op,"private"))assert(eg_shell_private(&shell)==!!n);
        else if(!strcmp(op,"locked"))assert(eg_lock.locked==!!n);
        else if(!strcmp(op,"entries"))assert(eg_lock.book[n/100].count==n%100);
        else if(!strcmp(op,"secret")){
            assert(router.modal && keyboard.sensitive && eg_shell_private(&shell));
            for(char *ch=arg;*ch;ch++)assert(!eg_keyboard_insert(&keyboard,modal.token,*ch));
            for(unsigned page=0;page<64;page++){
                bool found=false;
                for(unsigned j=0;j<modal.count;j++){
                    eg_keyboard_key_t k;
                    assert(eg_keyboard_mode_page_at(&modal.layout,(eg_keyboard_mode_t)modal.mode,modal.page,j,&k));
                    if(k.action==EG_KEYBOARD_KEY_ENTER)found=true;
                }
                if(found)break;
                type_key_action(0,page?EG_KEYBOARD_KEY_PAGE_NEXT:EG_KEYBOARD_KEY_MORE);paint();
            }
            uint32_t before_token=modal.token;
            type_key('!');advance(50);
            if(modal.token==before_token && router.modal)type_key('!');
            advance(25);
            assert(!router.modal || modal.token!=before_token);
            while(eg_auth_pending()){
                assert(clock_us()-start<30000000.0);
                yield_auth();advance(1);
            }
        }
        else if(!strcmp(op,"geotest"))geo_contracts();
        else if(!strcmp(op,"rejectfix"))assert(!eg_gps.fresh && eg_gps.rejected);
        else if(!strcmp(op,"expired"))assert(!eg_gps.fresh && !eg_gps.external);
        else if(!strcmp(op,"neighbor")){
            assert(add_node(disks,"User/tiles/16/10483",true));
            seed_file("User/tiles/16/10483/" TILE_Y ".png",fixture_png,sizeof(fixture_png));
        }
        else if(!strcmp(op,"tiles"))assert(eg_gps.tiles==n);
        else if(!strcmp(op,"longtrack")){
            assert(eg_gps.capacity>128);
            for(unsigned i=0;i<130;i++)advance(1000);
            assert(eg_gps.count>=128 && eg_gps.saved==eg_gps.count && !eg_gps.gaps);
            printf("Long track %u of %u points\n",eg_gps.count,eg_gps.capacity);
        }
        else if(!strcmp(op,"many"))assert(eg_gps.count>=128);
        else if(!strcmp(op,"poweroff")){
            assert(eg_gps.shutdown && eg_gps.clients && eg_gps.capacity>96);
            write_fault=true;
            advance(1100);
            assert(eg_gps.dirty && eg_gps.shutdown()!=ESP_OK && eg_gps.count);
            write_fault=false;
            assert(!eg_gps.shutdown() && !eg_gps.count && !eg_gps.tiles && !eg_gps.clients);
            assert(eg_gps.track==eg_gps.base && starts==stops);
            puts("Shutdown retry and release passed");
        }
        else if(!strcmp(op,"aidfault"))aid_fault=n;
        else if(!strcmp(op,"sent"))assert(aid_commands==n);
        else if(!strcmp(op,"notice"))assert(eg_gps.message && strstr(eg_gps.message,arg));
        else if(!strcmp(op,"damage")){
            node_t *f=lookup(disks,n==1?"User/map.pmtiles.002":"User/places.gpx");
            assert(f && f->n);
            if(n==1)f->n=0;else f->bytes[0]='!';
        }
        else if(!strcmp(op,"savedplace"))assert(eg_gps_place_valid(&eg_gps.places[0].point));
        else if(!strcmp(op,"tripok"))assert(lookup(disks,"User/trip2.egt") && eg_gps.count);
        else if(!strcmp(op,"gpswork"))gps_workload(n!=0);
        else if(!strcmp(op,"gpscheck")){
            assert(eg_gps_qualified() && eg_gps.stream.bad && eg_gps.stream.count==8);
            assert(eg_gps.track[0].alt==12300);
            assert(eg_gps.count>=3 && eg_gps.pack_count && eg_gps.history);
            assert(eg_gps.car.utc.year && eg_gps.places[0].point.utc.year);
            assert(lookup(disks,"User/track.gpx") && !eg_fs_owner_has_handles(&volumes,IX_OWNER));
            assert(eg_gps.clients==GPS_MANUAL && starts==1 && !stops);
            printf("GPS verified %u points %u bytes\n",eg_gps.count,(unsigned)sizeof(eg_gps));
        }
        else if(!strcmp(op,"overload")){
            assert(!eg_gps.gaps && eg_gps_qualified());
            gps_scenario(4);
            now+=EG_GNSS_POLL_MAX_GAP_US+1;
            eg_gps_poll(now);
            assert(eg_gps.gaps==1 && !eg_gps_qualified());
            gps_scenario(1);
            advance(1100);
            assert(eg_gps_qualified() && eg_gps.gaps==1);
            puts("GPS nominal gaps=0 injected=1 recovered=1");
        }
        else if(!strcmp(op,"torn")){
            node_t *file=lookup(disks,"User/track.egt");
            assert(file && file->n>4 && eg_gps.count==4);
            file->n--;
        }
        else if(!strcmp(op,"prefix")){
            assert(eg_gps.count==3 && !eg_gps.clients);
            assert(lookup(disks,"User/track.egt")->n==4+4*(sizeof(gps_point_t)+4)-1);
        }
        else if(!strcmp(op,"corruptpack")){
            node_t *file=lookup(disks,"User/map.egm");
            assert(file);file->bytes[0]=0;
        }
        else if(!strcmp(op,"retained"))assert(eg_gps.pack_count && !strcmp(eg_gps.credit,"Synthetic grid"));
        else if(!strcmp(op,"logging")){
            assert(eg_gps.clients==GPS_LOG && eg_gps.saved>=n && !eg_gps.paused);
        }
        else if(!strcmp(op,"interrupted")){
            assert(eg_gps.paused && eg_gps.dirty && eg_gps.count>eg_gps.saved);
            assert(!eg_fs_owner_has_handles(&volumes,IX_OWNER));
            if(media)assert(!lookup(disks+1,"User/track.egt"));
            puts("GPS interrupted write detected, unsaved samples retained");
        }
        else if(!strcmp(op,"place"))assert(!strcmp(eg_gps.places[eg_gps.index].name,arg));
        else if(!strcmp(op,"group"))assert(eg_gps.group[eg_gps.index]==n);
        else if(!strcmp(op,"noentry"))assert(!eg_gps.places[eg_gps.index].name[0]);
        else if(!strcmp(op,"balanced"))assert(!eg_gps.clients && starts==stops);
        else if(!strcmp(op,"remote"))assert(eg_gps_qualified() && eg_gps.external==!!n);
        else if(!strcmp(op,"scenario"))gps_scenario(n);
        else if(!strcmp(op,"pick"))pick(n);
        else if(!strcmp(op,"tap"))tap(n,false);
        else if(!strcmp(op,"hold"))tap(n,true);
        else if(!strcmp(op,"swipe"))swipe(*arg);
        else if(!strcmp(op,"key"))type_key(*arg);
        else if(!strcmp(op,"digits"))type_key_action(0,EG_KEYBOARD_KEY_NUMERIC);
        else if(!strcmp(op,"symbols"))type_key_action(0,EG_KEYBOARD_KEY_SYMBOLS);
        else if(!strcmp(op,"manual")){
            gps_point_t p=eg_gps.places[eg_gps.index].point;
            assert(p.flags==GPS_MANUAL_POINT && p.lat==10000000 && p.lon==-20000000 && !p.utc.year);
        }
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
#include "studio_fixture.inc"
#include "panel_host.inc"
int main(int argc,char **argv)
{
    unsigned w=480,h=800,cycles=0;psram=32;
    const char *file=NULL;bool smoke=false;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--size") && i+1<argc){if(sscanf(argv[++i],"%ux%u",&w,&h)!=2)return 2;}
        else if(!strcmp(argv[i],"--psram") && i+1<argc)psram=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--replay") && i+1<argc)file=argv[++i];
        else if(!strcmp(argv[i],"--stress") && i+1<argc)cycles=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--gps-snapshot") && i+1<argc){
            if(!snapshot_configure(argv[++i],getenv("EG_GPS_KEY")))return 2;
        }
        else if(!strcmp(argv[i],"--panel") && i+1<argc)port19=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--pipe-test"))auto19=true;
        else if(!strcmp(argv[i],"--state"))persist=true;
        else if(!strcmp(argv[i],"--catima") && i+1<argc)catima_file=argv[++i];
        else if(!strcmp(argv[i],"--card") && i+1<argc)card_file=argv[++i];
        else if(!strcmp(argv[i],"--lvgl"))compare=true;
        else if(!strcmp(argv[i],"--smoke"))smoke=true;
        else return 2;
    }
    if(w<128 || h<64 || w>1024 || h>1024 || psram>32 || (compare && (w<228 || h<200)))return 2;
#ifndef EG_COMPARE
    if(compare)return 2;
#endif
    if(port19 && (persist || catima_file || card_file || snapshot_path || file || cycles || smoke || port19>65535))return 2;
    if(!port19 && !file && !cycles && !smoke)persist=true;
    if(snapshot_path && (cycles || smoke))return 2;
    init(w,h);
    if(snapshot_path){
        eg_gps.clock_us=system_utc_us;assert(!eg_gps_provider(snapshot_fetch,false));
        eg_gps.device="Signed GPS feed";
    }
    if(port19){
        setvbuf(stdin,NULL,_IONBF,0);
        device.value[SH_PANEL]=0;device.writable|=1u<<SH_PANEL;
        device.value[SH_TIMEOUT]=300;
        inject(7);
    }
    now=1;advance(0);
    printf("geometry=%ux%u psram_mib=%u shell=%zu scratch=%zu\n",w,h,psram,sizeof(shell),sizeof(scratch));
    paint();
    if(port19)fflush(stdout);
    if(cycles){stress(cycles);if(cycles==1000 && !persist)manager_test();}
    if(port19 && auto19){
        char line[256];fflush(stdout);
        while(fgets(line,sizeof line,stdin)){advance(1);command19(line);eg_wipe(line,sizeof line);}
    }else if(file)replay(file);
    else if(!cycles){
#ifdef EG_DESKTOP
        desktop(smoke);
#else
        (void)smoke;return 2;
#endif
    }
    shutdown_ui();
    OPENSSL_cleanse(snapshot_key,sizeof(snapshot_key));
    printf("packets=%llu bytes=%llu faults=%u\n",packets,transferred,failures);
    return 0;
}
