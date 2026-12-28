#pragma once
#include "eg_peripherals.h"
#include "eg_i2c.h"
#include <string.h>

/* Caller owns the active bus and must keep it alive until all sensors close.
 * No bus installation, scanning, delays, cached readings or worker tasks.
 * Single-shot sensors return to idle autonomously even when a caller closes
 * before its conversion deadline. The I2C layer owns transaction guards. */
#define EG_SENSOR_WAIT_MS 20u
#define EG_SENSOR_MAX_AGE_US UINT64_C(1000000)
typedef struct {
    eg_i2c_bus_t *bus;
    eg_i2c_device_t device;
    uint64_t started_us, due_us;
    uint8_t kind;
} eg_sensor_i2c_t;
typedef enum { EG_SENSOR_START, EG_SENSOR_WAIT, EG_SENSOR_READY } eg_sensor_phase_t;

static inline esp_err_t eg_sensor_attach(eg_sensor_i2c_t *s,const eg_board_device_t *d,
                                        uint8_t owner,const char *driver,uint8_t a,uint8_t b)
{
    if(!s || !s->bus || !d || !d->id || !d->driver || eg_board_find_device(d->id)!=d ||
       !d->peripheral || d->kind!=EG_BOARD_I2C || strcmp(d->driver,driver) ||
       (d->config.i2c.address!=a && d->config.i2c.address!=b))return ESP_ERR_INVALID_ARG;
    if(s->due_us)return ESP_ERR_INVALID_STATE;
    return eg_i2c_device_open(&s->device,s->bus,owner,d->id,driver);
}
static inline esp_err_t eg_sensor_detach(eg_sensor_i2c_t *s)
{
    if(!s)return ESP_OK;
    esp_err_t e=eg_i2c_device_close(&s->device);
    if(!e){s->due_us=0;s->started_us=0;s->kind=0;}
    return e;
}
static inline esp_err_t eg_sensor_phase(eg_sensor_i2c_t *s,eg_measure_kind_t kind,uint64_t now,
                                       uint64_t delay,eg_peripheral_reading_t *out,eg_sensor_phase_t *phase)
{
    if(!s || !out || !phase || s->device.driver.state!=EG_DRIVER_ACTIVE)return ESP_ERR_INVALID_STATE;
    if(!s->due_us){
        if(now>=UINT64_MAX-delay)return ESP_ERR_INVALID_ARG;
        *phase=EG_SENSOR_START;return ESP_OK;
    }
    if(now<s->started_us || kind!=s->kind)return ESP_ERR_INVALID_ARG;
    if(now-s->started_us>EG_SENSOR_MAX_AGE_US){s->due_us=0;return ESP_ERR_INVALID_RESPONSE;}
    if(now<s->due_us){out->next_due_us=s->due_us;*phase=EG_SENSOR_WAIT;return ESP_OK;}
    s->due_us=0;*phase=EG_SENSOR_READY;return ESP_OK;
}
static inline void eg_sensor_started(eg_sensor_i2c_t *s,eg_measure_kind_t kind,uint64_t now,
                                     uint64_t delay,eg_peripheral_reading_t *out)
{
    s->kind=(uint8_t)kind;s->started_us=now;s->due_us=now+delay;out->next_due_us=s->due_us;
}
static inline esp_err_t eg_sensor_reg_read(eg_sensor_i2c_t *s,uint8_t reg,uint8_t *out,size_t n)
{
    return eg_i2c_write_read(&s->device,&reg,1,out,n,EG_SENSOR_WAIT_MS);
}
static inline esp_err_t eg_sensor_reg_write(eg_sensor_i2c_t *s,uint8_t reg,uint8_t value)
{
    const uint8_t bytes[]={reg,value};return eg_i2c_write(&s->device,bytes,sizeof(bytes),EG_SENSOR_WAIT_MS);
}
