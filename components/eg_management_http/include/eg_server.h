#pragma once
#include "eg_network.h"
#include "esp_http_server.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct eg_server eg_server_t;
typedef struct {
    /* Failure must leave stop safe, and retain any uncertain native handle.
     * Stop confirms task/socket quiescence before context can be reused. */
    esp_err_t (*start)(eg_server_t *,void *,uint16_t port);
    esp_err_t (*stop)(eg_server_t *,void *);
    void (*pump)(eg_server_t *,void *);
} eg_server_backend_t;
typedef esp_err_t (*eg_server_hold_t)(void *,bool acquire);
struct eg_server {
    eg_network_t *network;
    eg_connectivity_t *connections;
    TaskHandle_t owner_task;
    const eg_server_backend_t *backend;
    void *context;
    eg_server_hold_t hold;
    void *hold_context;
    httpd_handle_t handle;
    uint32_t generation,ip;
    esp_err_t error,cleanup_error;
    uint8_t kind,owner;
    bool initialized,busy,active,leased,held,attempted,quarantined;
};
/* Zero-init, owner-task only. The manager registers no hardware, task or
 * listener at boot. Dedicated owner ID must not be used by any other service.
 * Optional hold callback uses existing Power Manager no-sleep requirement.
 * No automatic interface activation/retry or fallback. */
esp_err_t eg_server_init(eg_server_t *,eg_network_t *,eg_connectivity_t *,
    unsigned owner,eg_server_hold_t,void *hold_context);
esp_err_t eg_server_start(eg_server_t *,unsigned kind,uint16_t port,
    const eg_server_backend_t *,void *context);
esp_err_t eg_server_http_start(eg_server_t *,unsigned kind,uint16_t port);
/* While active, owner drives pump nonblocking regularly (including headless).
 * Pump refreshes network events, checks lease/generation/IP and stops on loss.
 * Stop native server before releasing owned connection and power. Cleanup
 * uncertainty quarantines service/dependencies, no implicit retries. */
esp_err_t eg_server_pump(eg_server_t *);
esp_err_t eg_server_stop(eg_server_t *);
bool eg_server_sleep_quiescent(const eg_server_t *);
/* Internal native HTTP helpers. Wildcard SDK listener; validate accepted
 * destination IPv4 (including IPv4-mapped IPv6) before any response/API.
 * ip is immutable from pre-start to confirmed native stop. */
bool eg_http_local_address(const eg_server_t *,httpd_req_t *);
httpd_config_t eg_http_config(uint16_t port);
esp_err_t eg_http_register_health(eg_server_t *);
esp_err_t eg_http_reply(httpd_req_t *,const char *status,const char *type,const void *,size_t);
#ifdef __cplusplus
}
#endif
