#pragma once
#include "eg_peripherals.h"
#include "eg_onewire.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_onewire_t wire;
    eg_resources_t *resources;
    uint64_t started_us,due_us;
    uint8_t rom[8];
} eg_ds18b20_t;
esp_err_t eg_ds18b20_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_ds18b20_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_ds18b20_close(void *context);
#define EG_DS18B20_PROVIDER {.driver="sensor-ds18b20",.kind=EG_BOARD_GPIO,.measurements=EG_MEASURE_BIT(EG_MEASURE_TEMPERATURE_MC), \
    .open=eg_ds18b20_open,.sample=eg_ds18b20_read,.close=eg_ds18b20_close}
#ifdef __cplusplus
}
#endif
