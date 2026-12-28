#pragma once
#include "eg_peripherals.h"
#include "eg_driver.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Initialize with .resources only. Each session owns a dedicated pin;
 * ADC1 is leased for each calibrated measurement, not for session lifetime. */
typedef struct {
    eg_driver_t driver;
    eg_resources_t *resources;
    adc_oneshot_unit_handle_t adc;
    adc_cali_handle_t cal;
    esp_err_t fault;
    bool claimed, configured;
} eg_adc_native_t;
esp_err_t eg_adc_native_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_adc_native_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_adc_native_close(void *context);
#define EG_ADC_NATIVE_PROVIDER { .driver="adc-native",.kind=EG_BOARD_GPIO,.measurements=EG_MEASURE_BIT(EG_MEASURE_VOLTAGE_MV),.open=eg_adc_native_open,.sample=eg_adc_native_read,.close=eg_adc_native_close }
#ifdef __cplusplus
}
#endif
