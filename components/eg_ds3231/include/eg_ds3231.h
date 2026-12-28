#pragma once
#include "eg_sensor_i2c.h"
#include "eg_utc.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { eg_sensor_i2c_t io; } eg_ds3231_t;
/* Explicit read-only RTC session. No oscillator, alarm, status or clock writes.
 * Board must dedicate a DS3231 at 0x68 and provision UTC externally. */
esp_err_t eg_ds3231_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_ds3231_read(eg_ds3231_t *s,eg_utc_t *utc);
esp_err_t eg_ds3231_close(void *context);
#define EG_DS3231_PROVIDER {.driver="rtc-ds3231",.kind=EG_BOARD_I2C,.open=eg_ds3231_open,.close=eg_ds3231_close}
#ifdef __cplusplus
}
#endif
