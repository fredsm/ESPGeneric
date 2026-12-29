#pragma once
#include "eg_server.h"
#include "eg_https_exchange.h"
#include "freertos/semphr.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    const uint8_t *certificate,*key;
    size_t certificate_len,key_len;
} eg_https_identity_t;
/* Trusted optional single additional HTTPS route; registration occurs in
 * transactional native start and must not retain a caller's stack pointer. */
typedef esp_err_t (*eg_https_route_t)(eg_server_t *);
typedef struct {
    eg_server_t *server;
    eg_management_t *management;
    eg_management_auth_t *auth;
    eg_https_identity_t identity;
    eg_https_exchange_t exchange;
    portMUX_TYPE lock;
    SemaphoreHandle_t done;
    TickType_t offered_at;
    eg_https_route_t route;
} eg_https_t;
/* Explicit trusted owner call. Certificate and private key are supplied by
 * caller, immutable and valid until confirmed stop; no generated/default
 * identity or plaintext downgrade. Requires provisioned authentication.
 * Zero-init context; pump owner frequently while listener is active. */
esp_err_t eg_server_https_start(eg_server_t *,eg_https_t *,unsigned kind,uint16_t port,
    eg_management_t *,eg_management_auth_t *,const eg_https_identity_t *);
esp_err_t eg_server_https_start_route(eg_server_t *,eg_https_t *,unsigned kind,uint16_t port,
    eg_management_t *,eg_management_auth_t *,const eg_https_identity_t *,eg_https_route_t);
#ifdef __cplusplus
}
#endif
