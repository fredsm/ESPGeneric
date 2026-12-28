#pragma once
#include "eg_motion_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { eg_motion_i2c_t motion; } eg_mpu6050_t;
esp_err_t eg_mpu6050_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_mpu6050_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_mpu6050_close(void *context);
#define EG_MPU6050_PROVIDER {.driver="sensor-mpu6050",.measurements=(EG_MEASURE_BIT(EG_MEASURE_ACCEL_MG)|EG_MEASURE_BIT(EG_MEASURE_ANGULAR_MDPS)), \
    .kind=EG_BOARD_I2C,.open=eg_mpu6050_open,.sample=eg_mpu6050_read,.close=eg_mpu6050_close}
#ifdef __cplusplus
}
#endif
