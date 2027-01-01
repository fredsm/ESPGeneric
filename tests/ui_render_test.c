#include <assert.h>
#include <string.h>
#include "eg_ui_render.h"

static unsigned writes, pixels;
static bool fail;
static eg_display_region_t allowed;
static uint8_t format,last[EG_UI_RENDER_SCRATCH];
static esp_err_t start(void *c){(void)c;return ESP_OK;}
static esp_err_t stop(void *c){(void)c;return ESP_OK;}
static esp_err_t write(void *c,const eg_display_region_t *p,const void *bytes,size_t n)
{
    (void)c;
    assert(bytes && n && n<=EG_UI_RENDER_SCRATCH);
    assert(p->x>=allowed.x && p->y>=allowed.y);
    assert((uint32_t)p->x+p->width<=(uint32_t)allowed.x+allowed.width);
    assert((uint32_t)p->y+p->height<=(uint32_t)allowed.y+allowed.height);
    size_t row=format==EG_DISPLAY_MONO1?(p->width+7u)/8u:p->width*(format==EG_DISPLAY_RGB565?2u:3u);
    assert(n==row*p->height);
#ifdef EG_LIMIT_RENDER_MAX
    extern bool test_pressure;
    if(allowed.width>6)assert(n<=(test_pressure?128u:256u));
#endif
    memcpy(last,bytes,n);
    ++writes;pixels+=(unsigned)p->width*p->height;
    return fail?ESP_FAIL:ESP_OK;
}
static esp_err_t lease(void *c,uint8_t owner){(void)c;(void)owner;return ESP_OK;}
static esp_err_t invoke(void *c,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)c;(void)owner;(void)now;(void)a;(void)n;
    next->complete=true;next->result=(eg_tool_result_t){.value=42,.type=EG_TOOL_VALUE_U32};
    return ESP_OK;
}
static esp_err_t step(void *c,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{(void)c;(void)owner;(void)now;(void)next;return ESP_OK;}
static esp_err_t finish(void *c,uint8_t owner,eg_tool_exit_t why)
{(void)c;(void)owner;(void)why;return ESP_OK;}
static const eg_tool_ops_t ops={.start=invoke,.step=step,.stop=finish};
static void drain(eg_ui_render_t *r,uint8_t focus)
{
    uint8_t scratch[EG_UI_RENDER_SCRATCH];
    bool pending=true;
    unsigned iterations=0;
    while(pending){
#ifdef EG_LIMIT_RENDER_MAX
        extern bool test_pressure;
        test_pressure=iterations%2;
#endif
        unsigned before=writes;
        assert(!eg_ui_render_step(r,focus,UINT8_MAX,scratch,sizeof(scratch),&pending));
        assert(writes-before<=EG_UI_RENDER_PACKET_LIMIT);
#ifdef EG_LIMIT_RENDER_MAX
        assert(writes-before<=(test_pressure?4u:8u));
#endif
        assert(++iterations<10000);
    }
    unsigned before=writes;
    assert(!eg_ui_render_step(r,focus,1,scratch,sizeof(scratch),&pending) && !pending && writes==before);
}
static void raster(void)
{
    for(unsigned f=EG_DISPLAY_RGB565;f<=EG_DISPLAY_MONO1;f++){
        eg_display_t d={0};eg_capabilities_t caps;eg_event_bus_t events;eg_events_init(&events);
        const eg_display_provider_t panel={.start=start,.stop=stop,.write=write,.info={6,8,(uint8_t)f}};
        assert(eg_capabilities_init(&caps,0,0,EG_CAP_DISPLAY));
        assert(!eg_display_init(&d,&panel,&caps,&events));
        assert(!eg_display_start(&d));
        format=(uint8_t)f;allowed=(eg_display_region_t){0,0,6,8};
        uint8_t scratch[EG_UI_RENDER_SCRATCH];uint16_t x=0,y=0;
        uint32_t fg=f==EG_DISPLAY_MONO1?1:f==EG_DISPLAY_RGB565?0x1234:0x123456;
        assert(!eg_render_label_packet(&d,&allowed,"AB",2,1,fg,0,scratch,sizeof(scratch),&x,&y));
        assert(x==0 && y==8); /* AB clipped to whole A */
        if(f==EG_DISPLAY_MONO1)assert(last[0]==0x70);
        else if(f==EG_DISPLAY_RGB565)assert(last[0]==0 && last[1]==0 && last[2]==0x34 && last[3]==0x12);
        else assert(last[0]==0 && last[1]==0 && last[2]==0 && last[3]==0x12 && last[4]==0x34 && last[5]==0x56);
        assert(eg_render_label_packet(&d,&allowed,"A",1,1,fg,0,scratch,sizeof(scratch),&x,&y)==ESP_ERR_INVALID_ARG);
        assert(!eg_display_stop(&d));
    }
}
static void runtime(uint16_t width,uint16_t height,uint8_t f,bool provider,bool empty)
{
    eg_display_t d={0};eg_tools_t tools={0};eg_ui_t ui={0};eg_ui_render_t r={0};
    eg_capabilities_t caps;eg_event_bus_t events;eg_events_init(&events);
    const eg_tool_descriptor_t catalog[]={{.id=1,.name="SYSTEM INFO",.ops=&ops},{.id=2,.name="A LONG TOOL NAME"}};
    const eg_tool_binding_t binding={.admit=lease,.retire=lease,.events=&events,.foreground_owner=16,.background_owner=EG_RESOURCE_NO_OWNER};
    const eg_display_provider_t panel={.start=start,.stop=stop,.write=write,.info={width,height,f}};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_UI|EG_CAP_DISPLAY|EG_CAP_TOOLS));
    assert(eg_tools_init(&tools,empty?NULL:catalog,empty?0:2,&caps));
    assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_display_init(&d,provider?&panel:NULL,&caps,&events));
    assert(!eg_ui_init(&ui,&tools,&d));
    assert(!eg_ui_render_init(&r,&ui,&d));
    format=f;allowed=(eg_display_region_t){0,0,width,height};writes=pixels=0;
    drain(&r,0);assert(!writes);
    if(!provider)return;
    assert(!eg_display_start(&d));
    drain(&r,0);assert(writes && pixels>=(unsigned)width*height);
    if(!empty){
        eg_ui_status_t s;assert(!eg_ui_status(&ui,&s));
        assert(eg_ui_grid_cell(&s.grid,0,&allowed));
        writes=pixels=0;drain(&r,EG_UI_RENDER_NO_FOCUS);
        assert(writes && pixels==(unsigned)allowed.width*allowed.height);
        allowed=(eg_display_region_t){0,0,width,height};
        assert(!eg_ui_open(&ui,1));drain(&r,0);
        uint32_t token;assert(!eg_ui_launch(&ui,NULL,0,1,&token));
        uint16_t cut=height/2;
        allowed=(eg_display_region_t){0,cut,width,(uint16_t)(height-cut)};
        writes=0;drain(&r,0);assert(writes);
        allowed=(eg_display_region_t){0,0,width,height};
        assert(!eg_ui_home(&ui));
        uint8_t scratch[EG_UI_RENDER_SCRATCH];bool pending;
        assert(!eg_ui_render_step(&r,0,1,scratch,sizeof(scratch),&pending));
        assert(!eg_ui_open(&ui,2));
        drain(&r,0); /* route changed during frame */
        assert(!eg_display_stop(&d));drain(&r,0);
        assert(!eg_display_start(&d));writes=0;drain(&r,0);assert(writes);
        eg_ui_render_invalidate(&r);fail=true;
        assert(eg_ui_render_step(&r,0,1,scratch,sizeof(scratch),&pending)==ESP_FAIL && !pending);
        assert(d.state==EG_DISPLAY_FAULT);fail=false;
        assert(!eg_display_stop(&d));
    }
}
int main(void)
{
    raster();
    runtime(800,480,EG_DISPLAY_RGB565,true,false);
    runtime(480,800,EG_DISPLAY_RGB565,true,false);
    runtime(410,502,EG_DISPLAY_RGB888,true,false);
    runtime(128,64,EG_DISPLAY_MONO1,true,false);
    runtime(1,1,EG_DISPLAY_MONO1,true,false);
    runtime(80,160,EG_DISPLAY_RGB565,true,true);
    runtime(800,480,EG_DISPLAY_RGB565,false,false);
    return 0;
}
