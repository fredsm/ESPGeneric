#include "eg_lis3dh.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_lis3dh_t)<=96,"LIS3DH context budget");
#endif
#define CTRL1 0x20u
#define STANDBY 0x07u
#define RUN 0x57u
#define DELAY_US UINT64_C(40000)
esp_err_t eg_lis3dh_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_lis3dh_t *s=context;if(!s)return ESP_ERR_INVALID_ARG;
    eg_motion_i2c_t *m=&s->motion;
    esp_err_t e=eg_sensor_attach(&m->io,d,owner,"sensor-lis3dh",0x18,0x19);
    uint8_t id=0;
    if(!e)e=eg_sensor_reg_read(&m->io,0x0f,&id,1);
    if(!e && id!=0x33)e=ESP_ERR_INVALID_RESPONSE;
    if(e)return e;
    m->needs_standby=true;e=eg_motion_standby(m,CTRL1,STANDBY);
    /* Normal 10-bit +/-2g, BDU, little endian; no FIFO/IRQ/high-pass. */
    for(uint8_t reg=0x21;!e && reg<=0x25;++reg)
        e=eg_sensor_reg_write(&m->io,reg,reg==0x23?0x80:0);
    return e;
}
esp_err_t eg_lis3dh_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_lis3dh_t *s=context;
    if(!s || !out || kind!=EG_MEASURE_ACCEL_MG)return ESP_ERR_INVALID_ARG;
    eg_motion_i2c_t *m=&s->motion;eg_sensor_phase_t phase;
    bool had_pending=m->io.due_us!=0;
    esp_err_t e=eg_sensor_phase(&m->io,kind,now,DELAY_US,out,&phase);
    if(e){
        if(had_pending && !m->io.due_us && m->needs_standby)(void)eg_motion_standby(m,CTRL1,STANDBY);
        return e;
    }
    if(phase==EG_SENSOR_WAIT)return ESP_OK;
    uint8_t data[6];
    if(phase==EG_SENSOR_START){
        if(m->needs_standby)return ESP_ERR_INVALID_STATE;
        /* Drain any previous BDU-held sample before waking. */
        e=eg_sensor_reg_read(&m->io,0xa8,data,sizeof(data));if(e)return e;
        m->needs_standby=true;e=eg_sensor_reg_write(&m->io,CTRL1,RUN);
        if(e){(void)eg_motion_standby(m,CTRL1,STANDBY);return e;}
        eg_sensor_started(&m->io,kind,now,DELAY_US,out);return ESP_OK;
    }
    uint8_t cfg[4],status=0;
    e=eg_sensor_reg_read(&m->io,0xa0,cfg,sizeof(cfg));
    if(!e && (cfg[0]!=RUN || cfg[1] || cfg[2] || cfg[3]!=0x80))e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=eg_sensor_reg_read(&m->io,0x27,&status,1);
    if(!e && !(status&8u))e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=eg_sensor_reg_read(&m->io,0xa8,data,sizeof(data));
    esp_err_t stop=eg_motion_standby(m,CTRL1,STANDBY);
    if(e || stop)return e?e:stop;
    for(unsigned i=0;i<3;++i){
        uint16_t raw=(uint16_t)((uint16_t)data[2*i+1]<<8|data[2*i]);
        /* 10-bit left-aligned, 4 mg/LSB; ignore unused low bits. */
        int32_t count=eg_motion_s16((uint16_t)(raw&0xffc0u))/64;
        if(count<=-512||count>=511)return ESP_ERR_INVALID_RESPONSE;
        out->axes[i]=count*4;
    }
    out->vector=true;out->valid=true;return ESP_OK;
}
esp_err_t eg_lis3dh_close(void *context)
{
    eg_lis3dh_t *s=context;return eg_motion_finish(s?&s->motion:NULL,CTRL1,STANDBY);
}
