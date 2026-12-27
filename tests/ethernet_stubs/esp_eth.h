#pragma once
#include "esp_event.h"
#include "esp_netif.h"
typedef void *esp_eth_handle_t;
typedef struct mac esp_eth_mac_t;
typedef struct phy esp_eth_phy_t;
struct mac {esp_err_t (*del)(esp_eth_mac_t *);};
struct phy {esp_err_t (*del)(esp_eth_phy_t *);};
typedef struct {int dummy;} eth_mac_config_t;
typedef struct {int phy_addr,reset_gpio_num;} eth_phy_config_t;
typedef struct {esp_eth_mac_t *mac;esp_eth_phy_t *phy;} esp_eth_config_t;
#define ETH_MAC_DEFAULT_CONFIG() {0}
#define ETH_PHY_DEFAULT_CONFIG() {0}
#define ETH_DEFAULT_CONFIG(m,p) {m,p}
extern esp_event_base_t ETH_EVENT;
enum {ETHERNET_EVENT_START,ETHERNET_EVENT_STOP,ETHERNET_EVENT_CONNECTED,ETHERNET_EVENT_DISCONNECTED};
enum {IP_EVENT_ETH_GOT_IP,IP_EVENT_ETH_LOST_IP};
enum {ETH_CMD_S_MAC_ADDR};
typedef struct {esp_netif_t *esp_netif;} ip_event_got_ip_t;
typedef struct {int dummy;} esp_netif_config_t;
#define ESP_NETIF_DEFAULT_ETH() {0}
esp_netif_t *esp_netif_new(const esp_netif_config_t *);
void esp_netif_destroy(esp_netif_t *);
esp_err_t esp_netif_attach(esp_netif_t *,void *);
esp_err_t esp_eth_driver_install(const esp_eth_config_t *,esp_eth_handle_t *);
esp_err_t esp_eth_driver_uninstall(esp_eth_handle_t);
esp_err_t esp_eth_start(esp_eth_handle_t);
esp_err_t esp_eth_stop(esp_eth_handle_t);
esp_err_t esp_eth_ioctl(esp_eth_handle_t,int,void *);
esp_eth_phy_t *esp_eth_phy_new_ip101(const eth_phy_config_t *);
esp_eth_phy_t *esp_eth_phy_new_w5500(const eth_phy_config_t *);
