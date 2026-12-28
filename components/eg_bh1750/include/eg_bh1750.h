#pragma once
#include "eg_sensor_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_sensor_i2c_t io;
    bool needs_powerdown;
} eg_bh1750_t;
esp_err_t eg_bh1750_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_bh1750_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_bh1750_close(void *context);
#define EG_BH1750_PROVIDER {.driver="sensor-bh1750",.measurements=(EG_MEASURE_BIT(EG_MEASURE_LIGHT_MLUX)), \
    .kind=EG_BOARD_I2C,.open=eg_bh1750_open,.sample=eg_bh1750_read,.close=eg_bh1750_close}
#ifdef __cplusplus
}
#endif
