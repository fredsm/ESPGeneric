#pragma once
#include "eg_network.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

#ifdef EG_WIFI_HOSTED
#define EG_WIFI_HOTSPOT 0
#define eg_wifi_provider eg_hosted_wifi_provider
#else
#define EG_WIFI_HOTSPOT CONFIG_ESP_WIFI_SOFTAP_SUPPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define EG_WIFI_SCAN_LIMIT 16
typedef enum { EG_WIFI_IDLE, EG_WIFI_STARTING, EG_WIFI_CONNECTING, EG_WIFI_ONLINE,
               EG_WIFI_DISCONNECTING, EG_WIFI_STOPPED, EG_WIFI_QUARANTINED } eg_wifi_state_t;
typedef enum { EG_WIFI_OPEN, EG_WIFI_WPA2, EG_WIFI_WPA3 } eg_wifi_security_t;
typedef enum { EG_WIFI_SCAN_IDLE, EG_WIFI_SCAN_RUNNING, EG_WIFI_SCAN_DONE,
               EG_WIFI_SCAN_FAILED } eg_wifi_scan_state_t;
typedef struct {
    uint8_t ssid[33], bssid[6], channel, authmode;
    int8_t rssi;
} eg_wifi_ap_t;
typedef struct {
    esp_err_t error, cleanup_error;
    uint16_t total;
    uint8_t count, state;
} eg_wifi_scan_status_t;
typedef struct {
    esp_err_t error, cleanup_error;
    uint8_t state, disconnect_reason;
} eg_wifi_status_t;
typedef struct {
    eg_conn_provider_t provider;
#if EG_WIFI_HOTSPOT
    eg_conn_provider_t ap_provider;
    esp_netif_t *ap_netif;
    wifi_config_t *ap_config; /* borrowed only during synchronous activation */
    eg_net_config_t ap_ip;
    int64_t ap_deadline;
    uint32_t ap_generation;
    bool ap_attached, ap_driver, ap_accepting, ap_started, ap_stopped, ap_configuring;
    bool radio_fault;
#endif
#ifdef EG_WIFI_HOSTED
    esp_event_handler_instance_t hosted_handler;
    bool hosted_attempted, hosted_fault, hosted_stopping;
#endif
    uint8_t radio_modes;
    const eg_net_config_t *sta_config; /* synchronous profile request only */
    eg_connectivity_t *connections;
    eg_network_t *network;
    eg_capabilities_t *caps;
    TaskHandle_t owner;
    portMUX_TYPE lock;
    esp_netif_t *netif;
    esp_event_handler_instance_t wifi_handler, ip_handler, barrier_handler;
    eg_wifi_ap_t *scan_output;
    int64_t deadline, scan_deadline;
    uint32_t generation;
    eg_wifi_status_t status;
    eg_wifi_scan_status_t scan;
    uint8_t scan_capacity, scan_owner, pending, reason;
    bool init_attempted, start_attempted, attached, driver_attempted,
         accepting, linked, scan_ok, barrier_done, barrier_failed,
         scan_blocked, busy, initialized;
} eg_wifi_t;

/* Construct once before registering the descriptor. No hardware work.
 * The network registry must be initialized before a connection request.
 * Only the runtime owner may use the APIs, except SDK event callbacks. */
const eg_conn_provider_t *eg_wifi_provider(eg_wifi_t *w, eg_connectivity_t *connections,
                                          eg_network_t *network, eg_capabilities_t *caps);
/* Explicit connect after STA start is observed by the pump. SSID 1..32 bytes,
 * personal password 8..63 printable ASCII bytes (OPEN requires none).
 * No automatic connection or retries; no persistent credentials. */
esp_err_t eg_wifi_connect(eg_wifi_t *w, unsigned owner_id, const uint8_t *ssid, size_t ssid_len,
                          const char *password, size_t password_len,
                          eg_wifi_security_t security, uint32_t timeout_ms);
esp_err_t eg_wifi_disconnect(eg_wifi_t *w, unsigned owner_id);
/* One caller-owned array, valid until completion/cancel/stop or lease release.
 * Synchronous lease release revokes output even if the radio remains active.
 * Inspect scan cleanup status; uncertain cancellation blocks further scans. Only IDLE or
 * ONLINE radio; no scan while associating or disconnecting. */
esp_err_t eg_wifi_scan_begin(eg_wifi_t *w, unsigned owner_id, eg_wifi_ap_t *output, size_t capacity,
                             uint32_t timeout_ms);
esp_err_t eg_wifi_scan_cancel(eg_wifi_t *w, unsigned owner_id);
/* Deadline-aware owner pump; do not block the owner in console while active. */
esp_err_t eg_wifi_pump(eg_wifi_t *w, TickType_t wait_ticks);
esp_err_t eg_wifi_status(const eg_wifi_t *w, eg_wifi_status_t *out);
esp_err_t eg_wifi_scan_status(const eg_wifi_t *w, eg_wifi_scan_status_t *out);
/* On-demand diagnostics, no cached RSSI or background scans. */
esp_err_t eg_wifi_ap_info(eg_wifi_t *w, eg_wifi_ap_t *out);

#if EG_WIFI_HOTSPOT
/* Registration returns the second logical provider; same physical radio. */
const eg_conn_provider_t *eg_wifi_hotspot_provider(eg_wifi_t *w);
/* Secure, explicit synchronous activation with an AUTO lease. No credential
 * retained by this wrapper. AP must be started before adding STA. IPv4 is
 * local-only; channel 1..11, 1..4 clients. WPA2 personal only. */
esp_err_t eg_wifi_hotspot_start(eg_wifi_t *w,unsigned owner_id,const uint8_t *ssid,size_t len,
    const char *password,size_t pass_len,uint8_t channel,uint8_t clients);
#endif

/* Caller-owned RAM profile; no flash, auto-connect or retry. */
typedef struct {
    uint8_t ssid[32], password[63], ssid_len, password_len, security;
    eg_net_config_t network; /* DHCP default; optional static IPv4 */
} eg_wifi_profile_t;
esp_err_t eg_wifi_profile_set(eg_wifi_profile_t *p,const uint8_t *ssid,size_t len,
    const char *password,size_t pass_len,eg_wifi_security_t security);
/* Optional static IPv4 is supplied before acquiring the station lease.
 * All owners of an active interface share its configuration. */
esp_err_t eg_wifi_profile_request(eg_wifi_t *w,unsigned owner_id,const eg_wifi_profile_t *p);
void eg_wifi_profile_clear(eg_wifi_profile_t *p);
esp_err_t eg_wifi_profile_connect(eg_wifi_t *w,unsigned owner_id,
    const eg_wifi_profile_t *p,uint32_t timeout_ms);
#ifdef __cplusplus
}
#endif
