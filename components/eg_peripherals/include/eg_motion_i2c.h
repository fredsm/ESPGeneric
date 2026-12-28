#pragma once
#include "eg_sensor_i2c.h"
#include "eg_motion.h"

/* Unlike forced-mode environmental parts, these sensors keep converting
 * while awake. Always explicitly power down on completion/error/close.
 * An uncertain power state forbids another activation until explicit close. */
typedef struct {
    eg_sensor_i2c_t io;
    bool needs_standby;
} eg_motion_i2c_t;
static inline esp_err_t eg_motion_standby(eg_motion_i2c_t *m,uint8_t reg,uint8_t value)
{
    if(!m->needs_standby)return ESP_OK;
    esp_err_t e=eg_sensor_reg_write(&m->io,reg,value);
    uint8_t check=0;
    if(!e)e=eg_sensor_reg_read(&m->io,reg,&check,1);
    if(!e && check!=value)e=ESP_ERR_INVALID_RESPONSE;
    if(!e)m->needs_standby=false;
    return e;
}
static inline esp_err_t eg_motion_finish(eg_motion_i2c_t *m,uint8_t reg,uint8_t value)
{
    if(!m)return ESP_OK;
    esp_err_t e=eg_motion_standby(m,reg,value);
    return e?e:eg_sensor_detach(&m->io);
}
static inline int32_t eg_motion_s16(uint16_t raw)
{
    return raw<32768u?(int32_t)raw:(int32_t)raw-65536;
}
static inline int32_t eg_motion_scale(int32_t raw,int32_t multiplier,int32_t divisor)
{
    /* Inputs limited to signed 16-bit raw and multiplier 1000. */
    int32_t n=raw*multiplier;
    return (n>=0?n+divisor/2:n-divisor/2)/divisor;
}
