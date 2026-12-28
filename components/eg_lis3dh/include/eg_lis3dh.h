#pragma once
#include "eg_motion_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { eg_motion_i2c_t motion; } eg_lis3dh_t;
esp_err_t eg_lis3dh_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_lis3dh_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_lis3dh_close(void *context);
#define EG_LIS3DH_PROVIDER {.driver="sensor-lis3dh",.measurements=(EG_MEASURE_BIT(EG_MEASURE_ACCEL_MG)), \
    .kind=EG_BOARD_I2C,.open=eg_lis3dh_open,.sample=eg_lis3dh_read,.close=eg_lis3dh_close}
#ifdef __cplusplus
}
#endif
