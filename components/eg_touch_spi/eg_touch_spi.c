#include "eg_touch_spi.h"
#include "eg_touch_transform.h"
#include <string.h>

#define DRIVER "touch-xpt2046"
#define WAIT_MS 20u
typedef struct {
    eg_touch_provider_t provider;
    eg_spi_bus_t bus;
    eg_spi_device_t device;
    const eg_board_touch_t *binding;
    const eg_board_interface_t *interface;
    eg_resources_t *resources;
    uint8_t owner;
    bool bus_attempted, device_attempted, active;
} touch_spi_t;
static touch_spi_t touch;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(touch_spi_t)<=384,"resistive touch context budget");
#endif
static esp_err_t start(void *ctx)
{
    touch_spi_t *m=ctx;
    if(m->bus_attempted || m->device_attempted)return ESP_ERR_INVALID_STATE;
    m->bus_attempted=true;
    esp_err_t e=eg_spi_bus_open(&m->bus,m->resources,m->owner,m->interface->id);
    if(e)return e;
    m->device_attempted=true;
    e=eg_spi_device_open(&m->device,&m->bus,m->owner,m->binding->device,DRIVER);
    m->active=!e;
    return e;
}
static esp_err_t stop(void *ctx)
{
    touch_spi_t *m=ctx;
    m->active=false;
    esp_err_t e;
    if(m->bus.pending){
        e=eg_spi_drain(&m->device,WAIT_MS);if(e)return e;
    }
    if(m->device_attempted){
        e=eg_spi_device_close(&m->device);if(e)return e;
        m->device_attempted=false;
    }
    if(m->bus_attempted){
        e=eg_spi_bus_close(&m->bus);if(e)return e;
        m->bus_attempted=false;
    }
    return ESP_OK;
}
static esp_err_t adc(touch_spi_t *m,uint8_t cmd,uint16_t *value)
{
    /* 12-bit differential conversion; PD=00 powers down after each sample.
     * Native SPI owns persistent transfer storage even on timeout. */
    const uint8_t tx[]={cmd,0,0};
    uint8_t rx[3];
    esp_err_t e=eg_spi_transfer(&m->device,tx,rx,sizeof(tx),WAIT_MS);
    if(!e)*value=(((uint16_t)rx[1]<<8)|rx[2])>>3 & 4095u;
    return e;
}
static esp_err_t pressure(touch_spi_t *m,bool *pressed)
{
    uint16_t z1,z2;
    esp_err_t e=adc(m,0xb0,&z1);
    if(e)return e;
    e=adc(m,0xc0,&z2);
    if(e)return e;
    *pressed=z1 && z2>=z1 && (unsigned)z1+4095u-z2>=m->binding->pressure_min;
    return ESP_OK;
}
static uint16_t median(uint16_t a,uint16_t b,uint16_t c)
{
    if(a>b){uint16_t v=a;a=b;b=v;}
    if(b>c)b=c;
    return a>b?a:b;
}
static esp_err_t read_sample(void *ctx,eg_touch_sample_t *out)
{
    touch_spi_t *m=ctx;
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_touch_sample_t){0};
    if(!m->active)return ESP_ERR_INVALID_STATE;
    bool pressed=false;
    esp_err_t e=pressure(m,&pressed);
    if(e || !pressed)return e;
    uint16_t x[3],y[3];
    for(unsigned k=0;k<3;k++){
        e=adc(m,0xd0,&x[k]);if(e)return e;
        e=adc(m,0x90,&y[k]);if(e)return e;
    }
    e=pressure(m,&pressed);
    if(e || !pressed)return e;
    return eg_touch_transform(m->binding,median(x[0],x[1],x[2]),
                              median(y[0],y[1],y[2]),true,out);
}
const eg_touch_provider_t *eg_touch_spi_provider(eg_resources_t *r,uint8_t owner)
{
    const eg_board_touch_t *t=eg_board_touch();
    if(!r || owner>=EG_RESOURCE_OWNER_LIMIT || !eg_board_info()->routing_verified ||
        eg_board_info()->schema_version!=2 || !eg_touch_transform_valid(t) ||
        t->controller!=EG_BOARD_TOUCH_XPT2046 || !t->pressure_min || t->pressure_min>4095)return NULL;
    if(touch.resources)return touch.resources==r && touch.owner==owner?&touch.provider:NULL;
    if(!t->device)return NULL;
    const eg_board_device_t *d=eg_board_find_device(t->device);
    size_t n=0,m=0;
    const eg_board_device_t *all=eg_board_devices(&n);
    const eg_board_interface_t *interfaces=eg_board_interfaces(&m);
    if(!d || d->kind!=EG_BOARD_SPI || strcmp(d->driver,DRIVER) || d->interface_index>=m ||
        d->config.spi.mode || d->config.spi.cs_active_high ||
        d->config.spi.clock_hz<100000 || d->config.spi.clock_hz>2000000)return NULL;
    const eg_board_interface_t *i=&interfaces[d->interface_index];
    if(i->kind!=EG_BOARD_SPI || i->pins.spi.mosi==EG_BOARD_NO_PIN || i->pins.spi.miso==EG_BOARD_NO_PIN)return NULL;
    for(size_t k=0;k<n;k++)if(&all[k]!=d && all[k].interface_index==d->interface_index)return NULL;
    touch.resources=r;touch.owner=owner;touch.binding=t;touch.interface=i;
    touch.provider=(eg_touch_provider_t){start,stop,read_sample,&touch,t->width,t->height};
    return &touch.provider;
}
