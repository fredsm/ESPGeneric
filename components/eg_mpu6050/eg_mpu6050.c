#include "eg_mpu6050.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_mpu6050_t)<=96,"MPU6050 context budget");
#endif
#define POWER 0x6bu
#define SLEEP 0x40u
#define RUN 0x01u
#define DELAY_US UINT64_C(120000)
esp_err_t eg_mpu6050_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_mpu6050_t *s=context;if(!s)return ESP_ERR_INVALID_ARG;
    eg_motion_i2c_t *m=&s->motion;
    esp_err_t e=eg_sensor_attach(&m->io,d,owner,"sensor-mpu6050",0x68,0x69);
    uint8_t id=0;
    if(!e)e=eg_sensor_reg_read(&m->io,0x75,&id,1);
    if(!e && id!=0x68)e=ESP_ERR_INVALID_RESPONSE;
    if(e)return e;
    m->needs_standby=true;e=eg_motion_standby(m,POWER,SLEEP);
    /* 50Hz, DLPF 3, +/-250 dps, +/-2g, no FIFO or external IRQ. */
    static const uint8_t setup[][2]={{0x6c,0},{0x6a,0},{0x23,0},{0x38,0},
                                      {0x37,0},{0x19,19},{0x1a,3},{0x1b,0},{0x1c,0}};
    for(unsigned i=0;!e && i<sizeof(setup)/sizeof(setup[0]);++i)
        e=eg_sensor_reg_write(&m->io,setup[i][0],setup[i][1]);
    return e;
}
esp_err_t eg_mpu6050_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_mpu6050_t *s=context;
    if(!s || !out || (kind!=EG_MEASURE_ACCEL_MG && kind!=EG_MEASURE_ANGULAR_MDPS))
        return ESP_ERR_INVALID_ARG;
    eg_motion_i2c_t *m=&s->motion;eg_sensor_phase_t phase;
    bool had_pending=m->io.due_us!=0;
    esp_err_t e=eg_sensor_phase(&m->io,kind,now,DELAY_US,out,&phase);
    if(e){
        if(had_pending && !m->io.due_us && m->needs_standby)(void)eg_motion_standby(m,POWER,SLEEP);
        return e;
    }
    if(phase==EG_SENSOR_WAIT)return ESP_OK;
    if(phase==EG_SENSOR_START){
        if(m->needs_standby)return ESP_ERR_INVALID_STATE;
        m->needs_standby=true;e=eg_sensor_reg_write(&m->io,POWER,RUN);
        if(e){(void)eg_motion_standby(m,POWER,SLEEP);return e;}
        eg_sensor_started(&m->io,kind,now,DELAY_US,out);return ESP_OK;
    }
    uint8_t power[2],cfg[4],data[14];
    e=eg_sensor_reg_read(&m->io,POWER,power,sizeof(power));
    if(!e && (power[0]!=RUN || power[1]))e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=eg_sensor_reg_read(&m->io,0x19,cfg,sizeof(cfg));
    if(!e && (cfg[0]!=19 || cfg[1]!=3 || cfg[2] || cfg[3]))e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=eg_sensor_reg_read(&m->io,0x3b,data,sizeof(data));
    esp_err_t stop=eg_motion_standby(m,POWER,SLEEP);
    if(e || stop)return e?e:stop;
    unsigned offset=kind==EG_MEASURE_ACCEL_MG?0:8;
    for(unsigned i=0;i<3;++i){
        unsigned j=offset+2*i;
        int32_t raw=eg_motion_s16((uint16_t)((uint16_t)data[j]<<8|data[j+1]));
        if(raw==-32768 || raw==32767)return ESP_ERR_INVALID_RESPONSE;
        out->axes[i]=eg_motion_scale(raw,1000,kind==EG_MEASURE_ACCEL_MG?16384:131);
    }
    out->vector=true;out->valid=true;return ESP_OK;
}
esp_err_t eg_mpu6050_close(void *context)
{
    eg_mpu6050_t *s=context;return eg_motion_finish(s?&s->motion:NULL,POWER,SLEEP);
}
