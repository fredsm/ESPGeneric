#pragma once
#include "eg_sensor_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { eg_sensor_i2c_t io; bool needs_idle; } eg_ina219_t;
esp_err_t eg_ina219_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_ina219_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_ina219_close(void *context);
#define EG_INA219_PROVIDER {.driver="sensor-ina219",.kind=EG_BOARD_I2C, \
    .measurements=EG_MEASURE_BIT(EG_MEASURE_VOLTAGE_MV)|EG_MEASURE_BIT(EG_MEASURE_CURRENT_MA)|EG_MEASURE_BIT(EG_MEASURE_POWER_MW), \
    .open=eg_ina219_open,.sample=eg_ina219_read,.close=eg_ina219_close}
#ifdef __cplusplus
}
#endif
