#pragma once
#include "esp_eth.h"
typedef struct {int tx_en_num,txd0_num,txd1_num,crs_dv_num,rxd0_num,rxd1_num;} eth_mac_rmii_gpio_config_t;
typedef struct {struct {int mdc_num,mdio_num;} smi_gpio;
 struct {struct {int clock_mode,clock_gpio;} rmii;} clock_config;
 struct {eth_mac_rmii_gpio_config_t rmii;} emac_dataif_gpio;} eth_esp32_emac_config_t;
#define ETH_ESP32_EMAC_DEFAULT_CONFIG() {0}
#define EMAC_CLK_EXT_IN 1
esp_eth_mac_t *esp_eth_mac_new_esp32(const eth_esp32_emac_config_t *,const eth_mac_config_t *);
