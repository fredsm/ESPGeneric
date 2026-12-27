#pragma once
#include "esp_eth.h"
#include "driver/spi_master.h"
typedef struct {int int_gpio_num,host;spi_device_interface_config_t *dev;} eth_w5500_config_t;
#define ETH_W5500_DEFAULT_CONFIG(h,d) { .host=h,.dev=d }
esp_eth_mac_t *esp_eth_mac_new_w5500(const eth_w5500_config_t *,const eth_mac_config_t *);
