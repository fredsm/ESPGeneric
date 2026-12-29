#pragma once
#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>
typedef struct {uint32_t addr;} esp_ip4_addr_t;
typedef struct {esp_ip4_addr_t ip,netmask,gw;} esp_netif_ip_info_t;
typedef enum {ESP_IPADDR_TYPE_V4=0,ESP_IPADDR_TYPE_V6=6} esp_ip_addr_type_t;
typedef struct {union {esp_ip4_addr_t ip4;} u_addr;uint8_t type;} esp_ip_addr_t;
typedef struct {esp_ip_addr_t ip;} esp_netif_dns_info_t;
typedef enum {ESP_NETIF_DNS_MAIN,ESP_NETIF_DNS_BACKUP} esp_netif_dns_type_t;
typedef enum {ESP_NETIF_DHCP_INIT,ESP_NETIF_DHCP_STARTED,ESP_NETIF_DHCP_STOPPED} esp_netif_dhcp_status_t;
typedef enum {ESP_NETIF_DHCP_CLIENT=1,ESP_NETIF_DHCP_SERVER=2} esp_netif_flags_t;
typedef struct esp_netif {esp_netif_ip_info_t ip;uint32_t dns[2];bool up;int priority;
    esp_netif_flags_t flags;esp_netif_dhcp_status_t dhcp;esp_err_t ip_error,config_error;} esp_netif_t;
esp_err_t esp_netif_init(void);
bool esp_netif_is_netif_up(esp_netif_t *n);
esp_netif_flags_t esp_netif_get_flags(esp_netif_t *n);
esp_err_t esp_netif_dhcpc_get_status(esp_netif_t *n,esp_netif_dhcp_status_t *s);
esp_err_t esp_netif_dhcpc_stop(esp_netif_t *n);
esp_err_t esp_netif_dhcps_get_status(esp_netif_t *n,esp_netif_dhcp_status_t *s);
esp_err_t esp_netif_dhcps_stop(esp_netif_t *n);
esp_err_t esp_netif_set_ip_info(esp_netif_t *n,const esp_netif_ip_info_t *ip);
esp_err_t esp_netif_get_ip_info(esp_netif_t *n,esp_netif_ip_info_t *ip);
esp_err_t esp_netif_set_dns_info(esp_netif_t *n,esp_netif_dns_type_t t,esp_netif_dns_info_t *d);
esp_err_t esp_netif_get_dns_info(esp_netif_t *n,esp_netif_dns_type_t t,esp_netif_dns_info_t *d);
int esp_netif_set_route_prio(esp_netif_t *n,int p);
esp_netif_t *esp_netif_get_default_netif(void);

esp_err_t esp_netif_dhcps_start(esp_netif_t *n);

esp_err_t esp_netif_get_netif_impl_name(esp_netif_t *n,char *name);
