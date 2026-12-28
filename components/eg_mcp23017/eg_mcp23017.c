#include "eg_mcp23017.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_mcp23017_t)<=120,"MCP23017 context budget");
#endif
#define IODIR 0x00u
#define GPIO 0x12u
#define OLAT 0x14u
static esp_err_t get16(eg_mcp23017_t *s,uint8_t reg,uint16_t *out)
{
    uint8_t b[2];esp_err_t e=eg_sensor_reg_read(&s->io,reg,b,2);
    if(!e)*out=(uint16_t)((uint16_t)b[1]<<8|b[0]);
    return e;
}
static esp_err_t map_ok(eg_mcp23017_t *s)
{
    /* No register-map probing or switching. Require reset BANK=0, SEQOP=0. */
    uint16_t map=0;esp_err_t e=get16(s,0x0a,&map);
    return e?e:map?ESP_ERR_INVALID_STATE:ESP_OK;
}
static esp_err_t change(eg_mcp23017_t *s,uint8_t reg,uint16_t mask,bool high)
{
    uint16_t value=0,verify=0;esp_err_t e=map_ok(s);
    if(!e)e=get16(s,reg,&value);
    if(e)return e;
    uint16_t desired=high?(uint16_t)(value|mask):(uint16_t)(value&~mask);
    if(desired!=value){
        const uint8_t b[]={reg,(uint8_t)desired,(uint8_t)(desired>>8)};
        e=eg_i2c_write(&s->io.device,b,3,EG_SENSOR_WAIT_MS);
    }
    if(!e)e=get16(s,reg,&verify);
    if(!e && verify!=desired)e=ESP_ERR_INVALID_RESPONSE;
    return e;
}
static bool active(const eg_mcp23017_t *s)
{return s && s->io.device.driver.state==EG_DRIVER_ACTIVE && !s->fault;}
static bool owns(const eg_mcp23017_t *s,uint8_t owner,uint8_t pin)
{return active(s) && owner<EG_RESOURCE_OWNER_LIMIT && pin<16 && s->owners[pin]==owner;}
esp_err_t eg_mcp23017_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_mcp23017_t *s=context;
    if(!s || !d || d->kind!=EG_BOARD_I2C || d->config.i2c.address<0x20 || d->config.i2c.address>0x27)
        return ESP_ERR_INVALID_ARG;
    uint16_t i=d->config.i2c.expander.inputs,o=d->config.i2c.expander.outputs,init=d->config.i2c.expander.initial;
    if(!(i|o) || (i&o) || (init&~o))return ESP_ERR_INVALID_ARG;
    uint8_t a=d->config.i2c.address;
    esp_err_t e=eg_sensor_attach(&s->io,d,owner,"gpio-mcp23017",a,a);
    if(e)return e;
    memset(s->owners,EG_RESOURCE_NO_OWNER,sizeof(s->owners));
    uint16_t dir=0,pol=0,irq=0,pull=0;
    e=map_ok(s);
    if(!e)e=get16(s,IODIR,&dir);
    if(!e)e=get16(s,0x02,&pol);
    if(!e)e=get16(s,0x04,&irq);
    if(!e)e=get16(s,0x0c,&pull);
    if(!e && (dir!=UINT16_MAX || pol || irq || pull))e=ESP_ERR_INVALID_STATE;
    if(!e)s->fault=false;
    return e;
}
esp_err_t eg_mcp23017_claim(eg_mcp23017_t *s,uint8_t owner,uint8_t pin,bool output)
{
    if(!s || owner>=EG_RESOURCE_OWNER_LIMIT || pin>=16)return ESP_ERR_INVALID_ARG;
    if(!active(s) || s->owners[pin]!=EG_RESOURCE_NO_OWNER)return ESP_ERR_INVALID_STATE;
    uint16_t bit=(uint16_t)(1u<<pin);
    const eg_board_device_t *d=s->io.device.driver.device;
    if(!(bit&(output?d->config.i2c.expander.outputs:d->config.i2c.expander.inputs)))return ESP_ERR_NOT_SUPPORTED;
    uint16_t dir=0;esp_err_t e=map_ok(s);
    if(!e)e=get16(s,IODIR,&dir);
    if(!e && !(dir&bit))e=ESP_ERR_INVALID_STATE;
    if(e)return e;
    s->owners[pin]=owner;
    if(output){
        /* Lease before the first write. Latch safe level before enabling output. */
        s->enabled_outputs|=bit;
        e=change(s,OLAT,bit,(d->config.i2c.expander.initial&bit)!=0);
        if(!e)e=change(s,IODIR,bit,false);
        if(e)s->fault=true;
    }
    return e;
}
esp_err_t eg_mcp23017_read(eg_mcp23017_t *s,uint8_t owner,uint8_t pin,bool *level)
{
    if(!level)return ESP_ERR_INVALID_ARG;
    *level=false;
    if(!owns(s,owner,pin) || (s->enabled_outputs&(1u<<pin)))return ESP_ERR_INVALID_STATE;
    uint16_t dir=0,value=0,bit=(uint16_t)(1u<<pin);
    esp_err_t e=map_ok(s);if(!e)e=get16(s,IODIR,&dir);
    if(!e && !(dir&bit))e=ESP_ERR_INVALID_STATE;
    if(!e)e=get16(s,GPIO,&value);
    if(!e)*level=(value&bit)!=0;
    return e;
}
esp_err_t eg_mcp23017_write(eg_mcp23017_t *s,uint8_t owner,uint8_t pin,bool level)
{
    if(!owns(s,owner,pin) || !(s->enabled_outputs&(1u<<pin)))return ESP_ERR_INVALID_STATE;
    uint16_t dir=0,bit=(uint16_t)(1u<<pin);esp_err_t e=map_ok(s);
    if(!e)e=get16(s,IODIR,&dir);
    if(!e && (dir&bit))e=ESP_ERR_INVALID_STATE;
    if(!e)e=change(s,OLAT,bit,level);
    if(e)s->fault=true;
    return e;
}
esp_err_t eg_mcp23017_release(eg_mcp23017_t *s,uint8_t owner,uint8_t pin)
{
    if(!owns(s,owner,pin))return ESP_ERR_INVALID_STATE;
    uint16_t bit=(uint16_t)(1u<<pin);
    if(s->enabled_outputs&bit){
        esp_err_t e=change(s,IODIR,bit,true);
        if(e){s->fault=true;return e;}
        s->enabled_outputs&=(uint16_t)~bit;
    }
    s->owners[pin]=EG_RESOURCE_NO_OWNER;return ESP_OK;
}
esp_err_t eg_mcp23017_close(void *context)
{
    eg_mcp23017_t *s=context;if(!s)return ESP_OK;
    if(s->enabled_outputs){
        esp_err_t e=change(s,IODIR,s->enabled_outputs,true);if(e)return e;
        s->enabled_outputs=0;
    }
    esp_err_t e=eg_sensor_detach(&s->io);
    if(!e){memset(s->owners,EG_RESOURCE_NO_OWNER,sizeof(s->owners));s->fault=false;}
    return e;
}
