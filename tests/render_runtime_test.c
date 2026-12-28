#include "eg_render.h"
#include <assert.h>
#include <string.h>
static uint8_t screen[800*16*3];
static unsigned writes, fail_at;
static eg_display_info_t info;
static esp_err_t start(void *p){(void)p;return ESP_OK;}
static esp_err_t stop(void *p){(void)p;return ESP_OK;}
static esp_err_t write(void *p,const eg_display_region_t *r,const void *pixels,size_t bytes){
    (void)p; if(++writes==fail_at)return ESP_FAIL;
    const uint8_t *s=pixels;unsigned bpp=info.format==EG_DISPLAY_RGB565?2:3;
    unsigned stride=info.format==EG_DISPLAY_MONO1?(r->width+7u)/8u:r->width*bpp;
    assert(bytes==stride*r->height);
    for(unsigned y=0;y<r->height;y++)for(unsigned x=0;x<r->width;x++){
        unsigned dst=(r->y+y)*info.width+r->x+x;
        if(info.format==EG_DISPLAY_MONO1)screen[dst]=!!(s[y*stride+x/8]&(0x80u>>(x%8)));
        else memcpy(screen+dst*bpp,s+y*stride+x*bpp,bpp);
    }
    return ESP_OK;
}
static void run(uint8_t f){
    info=(eg_display_info_t){800,16,f};writes=fail_at=0;memset(screen,0,sizeof(screen));
    eg_capabilities_t caps;eg_display_t d={0};eg_event_bus_t ev;
    eg_events_init(&ev);assert(eg_capabilities_init(&caps,0,0,EG_CAP_DISPLAY));
    eg_display_provider_t p={start,stop,write,NULL,info};
    assert(!eg_display_init(&d,&p,&caps,&ev));assert(!eg_display_start(&d));
    uint8_t scratch[144];memset(scratch,0xa5,sizeof(scratch));
    uint32_t color=f==EG_DISPLAY_MONO1?1:f==EG_DISPLAY_RGB565?0x1234:0x123456;
    eg_display_region_t r={3,2,797,2};
    assert(!eg_render_fill(&d,&r,color,scratch,9));assert(writes>2);
    unsigned bpp=f==EG_DISPLAY_MONO1?1:f==EG_DISPLAY_RGB565?2:3;
    unsigned dst=(3*800+799)*bpp;
    assert(screen[dst]==(f==EG_DISPLAY_MONO1?1:f==EG_DISPLAY_RGB565?0x34:0x12));
    r=(eg_display_region_t){0,5,8,3};
    assert(!eg_render_outline(&d,&r,color,scratch,sizeof(scratch)));
    assert(screen[(6*800+1)*bpp]==0 && screen[(6*800+7)*bpp]!=0);
    uint8_t pixels[8]={0xff,0,0,0,0xff,0,0,0};
    r=(eg_display_region_t){20,1,1,2};unsigned row=f==EG_DISPLAY_MONO1?1:bpp;
    assert(!eg_render_rows(&d,&r,pixels,4+row,4));
    unsigned before=writes;
    assert(eg_render_rows(&d,&r,pixels,4+row-1,4)==ESP_ERR_INVALID_SIZE);
    assert(eg_render_rows(&d,&r,pixels,8,SIZE_MAX)==ESP_ERR_INVALID_SIZE);
    assert(eg_render_fill(&d,&r,UINT32_MAX,scratch,sizeof(scratch))==ESP_ERR_INVALID_ARG);
    assert(eg_render_text(&d,798,0,"A",1,color,0,scratch,sizeof(scratch))==ESP_ERR_INVALID_ARG);
    assert(eg_render_text(&d,0,0,"A",SIZE_MAX,color,0,scratch,sizeof(scratch))==ESP_ERR_INVALID_ARG);
    assert(writes==before);
    assert(!eg_render_text(&d,30,0,"a0?",3,color,0,scratch,sizeof(scratch)));
    assert(writes==before+3 && screen[(1*800+30)*bpp]!=0);
    fail_at=writes+1;
    assert(eg_render_fill(&d,&r,color,scratch,sizeof(scratch))==ESP_FAIL);
    assert(d.state==EG_DISPLAY_FAULT && !(caps.ready&EG_CAP_DISPLAY));
    assert(eg_render_rows(&d,&r,pixels,4+row,4)==ESP_ERR_INVALID_STATE);
    assert(!eg_display_stop(&d));
}
int main(void){run(EG_DISPLAY_RGB565);run(EG_DISPLAY_RGB888);run(EG_DISPLAY_MONO1);return 0;}
