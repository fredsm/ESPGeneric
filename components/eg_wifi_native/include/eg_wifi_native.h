#pragma once
#include "eg_network.h"
#include "esp_event.h"
#include "esp_wifi.h"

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
/* One caller-owned array, valid until completion/cancel/stop; cancel before
 * releasing its lease. The pump also detects a released scan owner. Only IDLE or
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

#ifdef __cplusplus
}
#endif
