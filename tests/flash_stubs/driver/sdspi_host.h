#pragma once
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "sdmmc_cmd.h"
typedef int sdspi_dev_handle_t;
typedef struct { spi_host_device_t host_id; gpio_num_t gpio_cs, gpio_cd, gpio_wp, gpio_int; } sdspi_device_config_t;
#define SDSPI_SLOT_NO_CD (-1)
#define SDSPI_SLOT_NO_WP (-1)
#define SDSPI_SLOT_NO_INT (-1)
#define SDSPI_DEVICE_CONFIG_DEFAULT() {.host_id=SPI2_HOST}
#define SDSPI_HOST_DEFAULT() {.slot=SPI2_HOST, .max_freq_khz=20000}
esp_err_t sdspi_host_init(void);
esp_err_t sdspi_host_init_device(const sdspi_device_config_t *, sdspi_dev_handle_t *);
esp_err_t sdspi_host_remove_device(sdspi_dev_handle_t);
esp_err_t sdspi_host_get_real_freq(sdspi_dev_handle_t, int *);
