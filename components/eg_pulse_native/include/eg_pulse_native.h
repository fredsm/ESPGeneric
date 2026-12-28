#pragma once
#include "eg_peripherals.h"
#include "eg_driver.h"
#include "driver/pulse_cnt.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Caller-owned native PCNT unit/channel, no task or user ISR. Read starts
 * a board-declared 10..1000 ms gate and reports a cooperative deadline. */
typedef struct {
    eg_driver_t driver;
    eg_resources_t *resources;
    pcnt_unit_handle_t unit;
    pcnt_channel_handle_t channel;
    uint64_t started_us;
    esp_err_t fault;
    uint8_t kind;
    bool enabled,running,gpio;
} eg_pulse_native_t;
esp_err_t eg_pulse_native_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_pulse_native_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_pulse_native_close(void *context);
#define EG_PULSE_NATIVE_PROVIDER { .driver="pulse-native",.kind=EG_BOARD_GPIO,.measurements=EG_MEASURE_BIT(EG_MEASURE_FREQUENCY_HZ)|EG_MEASURE_BIT(EG_MEASURE_PULSE_COUNT),.open=eg_pulse_native_open,.sample=eg_pulse_native_read,.close=eg_pulse_native_close }
#ifdef __cplusplus
}
#endif
