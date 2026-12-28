#pragma once
#include "eg_sensor_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_sensor_i2c_t io;
    uint16_t t1,p1;
    int16_t t2,t3,p2,p3,p4,p5,p6,p7,p8,p9,h2,h4,h5;
    uint8_t h1,h3;
    int8_t h6;
} eg_bme280_t;
esp_err_t eg_bme280_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_bme280_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_bme280_close(void *context);
#define EG_BME280_PROVIDER {.driver="sensor-bme280",.measurements=(EG_MEASURE_BIT(EG_MEASURE_TEMPERATURE_MC)|EG_MEASURE_BIT(EG_MEASURE_HUMIDITY_MPCT)|EG_MEASURE_BIT(EG_MEASURE_PRESSURE_PA)), \
    .kind=EG_BOARD_I2C,.open=eg_bme280_open,.sample=eg_bme280_read,.close=eg_bme280_close}
#ifdef __cplusplus
}
#endif
