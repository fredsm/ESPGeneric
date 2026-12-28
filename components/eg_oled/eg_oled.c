#include "eg_oled.h"
#include <stdlib.h>
#include <string.h>

#define WIDTH 128u
#define HEIGHT 64u
#define SHADOW_BYTES (WIDTH*HEIGHT/8u)
#define DRIVER "oled-ssd1306"
typedef struct {
    eg_display_provider_t provider;
    eg_i2c_bus_t bus;
    eg_i2c_device_t dev;
    const eg_board_interface_t *interface;
    const eg_board_device_t *binding;
    eg_resources_t *resources;
    uint8_t *shadow;
    uint8_t owner;
    bool bus_attempted, device_attempted, may_be_on;
} oled_t;
static oled_t oled;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(oled_t)<=160,"OLED context budget");
#endif
static esp_err_t send(oled_t *o,const uint8_t *p,size_t n)
{
    return eg_i2c_write(&o->dev,p,n,100);
}
static esp_err_t page(oled_t *o,unsigned p,unsigned x,unsigned n)
{
    const uint8_t cmd[]={0,0x21,(uint8_t)x,(uint8_t)(x+n-1),0x22,(uint8_t)p,(uint8_t)p};
    esp_err_t e=send(o,cmd,sizeof(cmd)); if(e) return e;
    uint8_t packet[WIDTH+1]; packet[0]=0x40;
    memcpy(packet+1,o->shadow+p*WIDTH+x,n);
    return send(o,packet,n+1);
}
static esp_err_t start(void *ctx)
{
    oled_t *o=ctx;
    if(o->shadow || o->bus_attempted || o->device_attempted) return ESP_ERR_INVALID_STATE;
    o->shadow=calloc(1,SHADOW_BYTES); if(!o->shadow) return ESP_ERR_NO_MEM;
    o->bus_attempted=true;
    esp_err_t e=eg_i2c_bus_open(&o->bus,o->resources,o->owner,o->interface->id);
    if(e) return e;
    o->device_attempted=true;
    e=eg_i2c_device_open(&o->dev,&o->bus,o->owner,o->binding->id,DRIVER); if(e) return e;
    /* Display off, clock, mux, offset, start line, internal charge pump,
     * horizontal addressing, segment remap, COM scan, COM pins, contrast,
     * precharge, VCOMH, RAM display, non-inverted, scrolling disabled. */
    const uint8_t init[]={0,0xae,0xd5,0x80,0xa8,0x3f,0xd3,0,0x40,0x8d,0x14,
        0x20,0,0xa1,0xc8,0xda,0x12,0x81,0x7f,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0x2e};
    o->may_be_on=true; /* partial initialization may enable charge pump */
    e=send(o,init,sizeof(init)); if(e) return e;
    for(unsigned p=0;p<HEIGHT/8;p++){e=page(o,p,0,WIDTH); if(e) return e;}
    const uint8_t on[]={0,0xaf};
    return send(o,on,sizeof(on));
}
static esp_err_t stop(void *ctx)
{
    oled_t *o=ctx; esp_err_t e;
    if(o->may_be_on){
        const uint8_t off[]={0,0xae,0x8d,0x10};
        e=send(o,off,sizeof(off)); if(e) return e;
        o->may_be_on=false;
    }
    if(o->device_attempted){
        e=eg_i2c_device_close(&o->dev); if(e) return e;
        o->device_attempted=false;
    }
    if(o->bus_attempted){
        e=eg_i2c_bus_close(&o->bus); if(e) return e;
        o->bus_attempted=false;
    }
    free(o->shadow); o->shadow=NULL;
    return ESP_OK;
}
static esp_err_t write(void *ctx,const eg_display_region_t *r,const void *pixels,size_t bytes)
{
    oled_t *o=ctx;
    if(!o->shadow || !o->may_be_on) return ESP_ERR_INVALID_STATE;
    if(!r || !pixels || !r->width || !r->height || r->x>=WIDTH || r->y>=HEIGHT ||
        r->width>WIDTH-r->x || r->height>HEIGHT-r->y) return ESP_ERR_INVALID_ARG;
    size_t stride=(r->width+7u)/8u;
    if(bytes!=stride*r->height) return ESP_ERR_INVALID_SIZE;
    const uint8_t *src=pixels;
    for(unsigned y=0;y<r->height;y++) for(unsigned x=0;x<r->width;x++){
        unsigned py=r->y+y;
        uint8_t *dst=o->shadow+(py/8u)*WIDTH+r->x+x;
        uint8_t mask=(uint8_t)(1u<<(py&7u));
        if(src[y*stride+x/8u]&(0x80u>>(x&7u))) *dst|=mask; else *dst&=(uint8_t)~mask;
    }
    for(unsigned p=r->y/8u;p<=(r->y+r->height-1u)/8u;p++){
        esp_err_t e=page(o,p,r->x,r->width); if(e) return e;
    }
    return ESP_OK;
}
const eg_display_provider_t *eg_oled_provider(eg_resources_t *r,uint8_t owner)
{
    if(!r || owner>=EG_RESOURCE_OWNER_LIMIT || !eg_board_info()->routing_verified ||
        eg_board_info()->schema_version!=2) return NULL;
    if(oled.resources) return oled.resources==r && oled.owner==owner?&oled.provider:NULL;
    size_t n=0,m=0; const eg_board_device_t *d=eg_board_devices(&n);
    const eg_board_interface_t *i=eg_board_interfaces(&m);
    const eg_board_device_t *binding=NULL;
    for(size_t k=0;k<n;k++) if(!strcmp(d[k].driver,DRIVER)){
        if(binding || d[k].kind!=EG_BOARD_I2C || d[k].interface_index>=m ||
           (d[k].config.i2c.address!=0x3c && d[k].config.i2c.address!=0x3d)) return NULL;
        binding=&d[k];
    }
    if(!binding || i[binding->interface_index].kind!=EG_BOARD_I2C) return NULL;
    /* The app owns this bus; don't silently contend with other clients. */
    for(size_t k=0;k<n;k++) if(&d[k]!=binding && d[k].interface_index==binding->interface_index) return NULL;
    oled.resources=r; oled.owner=owner; oled.binding=binding; oled.interface=&i[binding->interface_index];
    oled.provider=(eg_display_provider_t){start,stop,write,&oled,{WIDTH,HEIGHT,EG_DISPLAY_MONO1}};
    return &oled.provider;
}
