#include "eg_ina219.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ina219_t)<=96,"INA219 context budget");
#endif
#define IDLE 0x3998u
#define TRIGGER 0x399bu
#define DELAY_US UINT64_C(25000)
static esp_err_t read16(eg_ina219_t *s,uint8_t reg,uint16_t *out)
{
    uint8_t b[2];esp_err_t e=eg_sensor_reg_read(&s->io,reg,b,2);
    if(!e)*out=(uint16_t)((uint16_t)b[0]<<8|b[1]);
    return e;
}
static esp_err_t configure(eg_ina219_t *s,uint16_t value)
{
    const uint8_t b[]={0,(uint8_t)(value>>8),(uint8_t)value};
    esp_err_t e=eg_i2c_write(&s->io.device,b,3,EG_SENSOR_WAIT_MS);
    return e;
}
static esp_err_t idle(eg_ina219_t *s)
{
    if(!s->needs_idle)return ESP_OK;
    uint16_t cfg=0;esp_err_t e=configure(s,IDLE);
    if(!e)e=read16(s,0,&cfg);
    if(!e && cfg!=IDLE)e=ESP_ERR_INVALID_RESPONSE;
    if(!e)s->needs_idle=false;
    return e;
}
esp_err_t eg_ina219_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_ina219_t *s=context;
    if(!s || !d || d->kind!=EG_BOARD_I2C || d->config.i2c.address<0x40 || d->config.i2c.address>0x4f ||
       d->config.i2c.shunt_milliohms<1 || d->config.i2c.shunt_milliohms>1000)return ESP_ERR_INVALID_ARG;
    uint8_t a=d->config.i2c.address;
    esp_err_t e=eg_sensor_attach(&s->io,d,owner,"sensor-ina219",a,a);
    if(e)return e;
    /* INA219 has no identity register; check the reserved config bits. */
    uint16_t cfg=0;e=read16(s,0,&cfg);
    if(!e && (cfg&0xc000u))e=ESP_ERR_INVALID_RESPONSE;
    if(e)return e;
    s->needs_idle=true;return idle(s);
}
static int32_t rounded(int64_t n,int32_t d){return (int32_t)((n>=0?n+d/2:n-d/2)/d);}
esp_err_t eg_ina219_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_ina219_t *s=context;
    if(!s || !out || (kind!=EG_MEASURE_VOLTAGE_MV && kind!=EG_MEASURE_CURRENT_MA && kind!=EG_MEASURE_POWER_MW))
        return ESP_ERR_INVALID_ARG;
    bool pending=s->io.due_us!=0;eg_sensor_phase_t phase;
    esp_err_t e=eg_sensor_phase(&s->io,kind,now,DELAY_US,out,&phase);
    if(e){if(pending && !s->io.due_us)(void)idle(s);return e;}
    if(phase==EG_SENSOR_WAIT)return ESP_OK;
    if(phase==EG_SENSOR_START){
        if(s->needs_idle)return ESP_ERR_INVALID_STATE;
        s->needs_idle=true;e=configure(s,TRIGGER);
        if(e){(void)idle(s);return e;}
        eg_sensor_started(&s->io,kind,now,DELAY_US,out);return ESP_OK;
    }
    uint16_t cfg=0,bus=0,shunt=0;
    e=read16(s,0,&cfg);
    if(!e && cfg!=TRIGGER)e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=read16(s,2,&bus);
    if(!e && ((bus&3u)!=2u || (bus&4u)))e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=read16(s,1,&shunt);
    esp_err_t stop=idle(s);
    if(e || stop)return e?e:stop;
    int32_t mv=(bus>>3)*4,raw=shunt<32768u?(int32_t)shunt:(int32_t)shunt-65536;
    if(mv>26000 || raw<=-32000 || raw>=32000)return ESP_ERR_INVALID_RESPONSE;
    int32_t r=s->io.device.driver.device->config.i2c.shunt_milliohms;
    if(kind==EG_MEASURE_VOLTAGE_MV)out->value=mv;
    else if(kind==EG_MEASURE_CURRENT_MA)out->value=rounded((int64_t)raw*10,r);
    else out->value=rounded((int64_t)mv*raw*10,r*1000);
    out->valid=true;return ESP_OK;
}
esp_err_t eg_ina219_close(void *context)
{
    eg_ina219_t *s=context;
    if(!s)return ESP_OK;
    esp_err_t e=idle(s);return e?e:eg_sensor_detach(&s->io);
}
