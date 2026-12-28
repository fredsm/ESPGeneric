#pragma once
#include "eg_peripherals.h"
#include "eg_driver.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Initialize with .resources only. Board slot 1..3 pairs one LEDC timer
 * and channel; slot 0 belongs exclusively to the existing backlight. */
typedef struct {
    eg_driver_t driver;
    eg_resources_t *resources;
    bool gpio,timer,channel;
} eg_pwm_native_t;
esp_err_t eg_pwm_native_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_pwm_native_set(eg_pwm_native_t *p,uint16_t permille);
esp_err_t eg_pwm_native_close(void *context);
#define EG_PWM_NATIVE_PROVIDER { .driver="pwm-native",.kind=EG_BOARD_GPIO,.open=eg_pwm_native_open,.close=eg_pwm_native_close }
#ifdef __cplusplus
}
#endif
