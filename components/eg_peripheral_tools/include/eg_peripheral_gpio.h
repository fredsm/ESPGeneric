#pragma once
#include "eg_gpio.h"
#include "eg_peripherals.h"
/* Selected only with peripheral-tools and the native GPIO driver.
 * The board must explicitly mark this logical GPIO as a peripheral. */
typedef struct {eg_gpio_t gpio;eg_resources_t *resources;} eg_peripheral_gpio_t;
esp_err_t eg_peripheral_gpio_open(void *context,const eg_board_device_t *d,uint8_t owner);
esp_err_t eg_peripheral_gpio_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out);
esp_err_t eg_peripheral_gpio_close(void *context);
#define EG_PERIPHERAL_GPIO_PROVIDER {.driver="gpio",.kind=EG_BOARD_GPIO,.measurements=EG_MEASURE_BIT(EG_MEASURE_LEVEL), \
    .open=eg_peripheral_gpio_open,.sample=eg_peripheral_gpio_read,.close=eg_peripheral_gpio_close}
