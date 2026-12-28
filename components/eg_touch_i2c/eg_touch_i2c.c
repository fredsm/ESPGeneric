#include "eg_touch_i2c.h"
#include "eg_touch_transform.h"
#include <string.h>

#define DRIVER "touch-capacitive"
#define WAIT_MS 20u
typedef struct {
    eg_touch_provider_t provider;
    eg_i2c_bus_t bus;
    eg_i2c_device_t device;
    const eg_board_touch_t *binding;
    const eg_board_interface_t *interface;
    eg_resources_t *resources;
    eg_touch_sample_t last;
    uint8_t owner;
    bool bus_attempted, device_attempted, active;
} touch_i2c_t;
static touch_i2c_t touch;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(touch_i2c_t)<=160,"capacitive touch context budget");
#endif

static esp_err_t gt_read(touch_i2c_t *m,uint16_t reg,uint8_t *out,size_t n)
{
    const uint8_t addr[]={reg>>8,reg&255u};
    return eg_i2c_write_read(&m->device,addr,sizeof(addr),out,n,WAIT_MS);
}

static esp_err_t start(void *ctx)
{
    touch_i2c_t *m=ctx;
    if(m->bus_attempted || m->device_attempted)return ESP_ERR_INVALID_STATE;
    m->last=(eg_touch_sample_t){0};
    m->bus_attempted=true;
    esp_err_t e=eg_i2c_bus_open(&m->bus,m->resources,m->owner,m->interface->id);
    if(e)return e;
    m->device_attempted=true;
    e=eg_i2c_device_open(&m->device,&m->bus,m->owner,m->binding->device,DRIVER);
    if(e)return e;
    if(m->binding->controller==EG_BOARD_TOUCH_GT911){
        uint8_t id[4];
        e=gt_read(m,0x8140,id,sizeof(id));
        if(!e && memcmp(id,"911",3))e=ESP_ERR_INVALID_RESPONSE;
    }else{
        const uint8_t reg=0xa3;
        uint8_t id=0;
        e=eg_i2c_write_read(&m->device,&reg,1,&id,1,WAIT_MS);
        if(!e && id!=0x06 && id!=0x36 && id!=0x64)e=ESP_ERR_INVALID_RESPONSE;
    }
    m->active=!e;
    return e;
}
static esp_err_t stop(void *ctx)
{
    touch_i2c_t *m=ctx;
    m->active=false;
    m->last=(eg_touch_sample_t){0};
    esp_err_t e;
    if(m->device_attempted){
        e=eg_i2c_device_close(&m->device);if(e)return e;
        m->device_attempted=false;
    }
    if(m->bus_attempted){
        e=eg_i2c_bus_close(&m->bus);if(e)return e;
        m->bus_attempted=false;
    }
    return ESP_OK;
}
static esp_err_t read_ft(touch_i2c_t *m,eg_touch_sample_t *out)
{
    const uint8_t reg=0x02;
    uint8_t data[5];
    esp_err_t e=eg_i2c_write_read(&m->device,&reg,1,data,sizeof(data),WAIT_MS);
    if(e)return e;
    unsigned count=data[0]&15u;
    if(!count)return ESP_OK;
    unsigned event=data[1]>>6;
    if(count>2 || event==3)return ESP_ERR_INVALID_RESPONSE;
    if(event==1)return ESP_OK; /* lift-up */
    uint16_t x=((data[1]&15u)<<8)|data[2], y=((data[3]&15u)<<8)|data[4];
    return eg_touch_transform(m->binding,x,y,false,out);
}
static esp_err_t read_gt(touch_i2c_t *m,eg_touch_sample_t *out)
{
    uint8_t data[9];
    esp_err_t e=gt_read(m,0x814e,data,sizeof(data));
    if(e)return e;
    if(!(data[0]&0x80u)){
        *out=m->last; /* no new frame: do not synthesize a release */
        return ESP_OK;
    }
    unsigned count=data[0]&15u;
    if(count>5)e=ESP_ERR_INVALID_RESPONSE;
    else if(count && !(data[0]&0x60u)){
        if(data[1]>15)e=ESP_ERR_INVALID_RESPONSE;
        else e=eg_touch_transform(m->binding,data[2]|((uint16_t)data[3]<<8),
                                 data[4]|((uint16_t)data[5]<<8),false,out);
    }
    /* Consume every ready frame, including invalid data, before returning.
     * A failed acknowledgement must never publish a new valid sample. */
    const uint8_t ack[]={0x81,0x4e,0};
    esp_err_t a=eg_i2c_write(&m->device,ack,sizeof(ack),WAIT_MS);
    if(a)return a;
    if(!e)m->last=*out;
    return e;
}
static esp_err_t read_sample(void *ctx,eg_touch_sample_t *out)
{
    touch_i2c_t *m=ctx;
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_touch_sample_t){0};
    if(!m->active)return ESP_ERR_INVALID_STATE;
    return m->binding->controller==EG_BOARD_TOUCH_GT911?read_gt(m,out):read_ft(m,out);
}
const eg_touch_provider_t *eg_touch_i2c_provider(eg_resources_t *r,uint8_t owner)
{
    const eg_board_touch_t *t=eg_board_touch();
    if(!r || owner>=EG_RESOURCE_OWNER_LIMIT || !eg_board_info()->routing_verified ||
        eg_board_info()->schema_version!=2 || !eg_touch_transform_valid(t) || t->pressure_min ||
        (t->controller!=EG_BOARD_TOUCH_FT6X36 && t->controller!=EG_BOARD_TOUCH_GT911))return NULL;
    if(touch.resources)return touch.resources==r && touch.owner==owner?&touch.provider:NULL;
    if(!t->device)return NULL;
    const eg_board_device_t *d=eg_board_find_device(t->device);
    size_t n=0,m=0;
    const eg_board_device_t *all=eg_board_devices(&n);
    const eg_board_interface_t *interfaces=eg_board_interfaces(&m);
    if(!d || d->kind!=EG_BOARD_I2C || strcmp(d->driver,DRIVER) || d->interface_index>=m ||
        interfaces[d->interface_index].kind!=EG_BOARD_I2C)return NULL;
    unsigned address=d->config.i2c.address;
    if(t->controller==EG_BOARD_TOUCH_FT6X36?address!=0x38:(address!=0x14 && address!=0x5d))return NULL;
    for(size_t k=0;k<n;k++)if(&all[k]!=d && all[k].interface_index==d->interface_index)return NULL;
    touch.resources=r;touch.owner=owner;touch.binding=t;touch.interface=&interfaces[d->interface_index];
    touch.provider=(eg_touch_provider_t){start,stop,read_sample,&touch,t->width,t->height};
    return &touch.provider;
}
