#pragma once
#include "eg_sensor_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_sensor_i2c_t io;
} eg_sht31_t;
esp_err_t eg_sht31_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_sht31_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_sht31_close(void *context);
#define EG_SHT31_PROVIDER {.driver="sensor-sht31",.measurements=(EG_MEASURE_BIT(EG_MEASURE_TEMPERATURE_MC)|EG_MEASURE_BIT(EG_MEASURE_HUMIDITY_MPCT)), \
    .kind=EG_BOARD_I2C,.open=eg_sht31_open,.sample=eg_sht31_read,.close=eg_sht31_close}
#ifdef __cplusplus
}
#endif
