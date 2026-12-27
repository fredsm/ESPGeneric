#pragma once
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi_default.h"
#define ESP_ERR_WIFI_NOT_INIT 0x3001
#define ESP_ERR_WIFI_NOT_STARTED 0x3002
enum {WIFI_EVENT_STA_START,WIFI_EVENT_STA_CONNECTED,WIFI_EVENT_STA_DISCONNECTED,WIFI_EVENT_STA_STOP,WIFI_EVENT_SCAN_DONE,WIFI_EVENT_AP_START,WIFI_EVENT_AP_STOP};
enum {IP_EVENT_STA_GOT_IP,IP_EVENT_STA_LOST_IP};
enum {WIFI_STORAGE_RAM,WIFI_MODE_STA,WIFI_IF_STA,WIFI_AUTH_OPEN,WIFI_AUTH_WPA2_PSK,WIFI_AUTH_WPA3_PSK,WPA3_SAE_PWE_BOTH,WIFI_SCAN_TYPE_ACTIVE,WIFI_MODE_AP,WIFI_MODE_APSTA,WIFI_IF_AP};
typedef struct {int nvs_enable;} wifi_init_config_t;
#define WIFI_INIT_CONFIG_DEFAULT() ((wifi_init_config_t){.nvs_enable=1})
typedef struct {uint8_t reason;} wifi_event_sta_disconnected_t;
typedef struct {uint32_t status;} wifi_event_sta_scan_done_t;
typedef struct {esp_netif_t *esp_netif;} ip_event_got_ip_t;
typedef struct {uint8_t ssid[32],password[64];struct {int authmode,rssi;} threshold;
    struct {bool capable,required;} pmf_cfg;int sae_pwe_h2e;} wifi_sta_config_t;
typedef struct {uint8_t ssid[32],password[64],ssid_len,channel,max_connection;int authmode;
    struct {bool capable,required;} pmf_cfg;} wifi_ap_config_t;
typedef union {wifi_sta_config_t sta;wifi_ap_config_t ap;} wifi_config_t;
typedef struct {uint8_t ssid[33],bssid[6],primary;int authmode;int8_t rssi;} wifi_ap_record_t;
typedef struct {int scan_type;struct {struct {int min,max;} active;} scan_time;} wifi_scan_config_t;
esp_err_t esp_wifi_init(const wifi_init_config_t *);
esp_err_t esp_wifi_deinit(void);
esp_err_t esp_wifi_set_storage(int);
esp_err_t esp_wifi_set_mode(int);
esp_err_t esp_wifi_start(void);
esp_err_t esp_wifi_stop(void);
esp_err_t esp_wifi_set_config(int,wifi_config_t *);
esp_err_t esp_wifi_connect(void);
esp_err_t esp_wifi_disconnect(void);
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *,bool);
esp_err_t esp_wifi_scan_stop(void);
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *);
esp_err_t esp_wifi_scan_get_ap_record(wifi_ap_record_t *);
esp_err_t esp_wifi_clear_ap_list(void);
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *);
