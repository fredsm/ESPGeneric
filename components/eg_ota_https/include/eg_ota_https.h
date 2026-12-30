#pragma once
#include "eg_ota.h"
#include "eg_ota_https_transport.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint32_t token, image_bytes, written_bytes;
    esp_err_t error, cleanup_error;
} eg_ota_https_result_t;

/* Explicit synchronous network owner-task operation. Caller reserves an
 * exclusive connection owner ID (or explicitly borrows its held lease)
 * and supplies 1024 bytes of scratch (not
 * retained). Config, URLs, CA and scratch remain valid throughout the call.
 * Only an existing ready STA/Ethernet default route is eligible. No radio
 * startup, route override, redirect, retry, boot selection or reboot.
 * Do not invoke from callbacks/dispatch, or concurrently with OTA APIs.
 * Native timeouts bound individual IO; cooperative deadline checked between
 * SDK calls. Success means authenticated STAGED, not activation. */
esp_err_t eg_ota_https_download(eg_ota_t *ota, eg_network_t *network,
    unsigned kind, unsigned owner, const eg_ota_https_config_t *config,
    uint8_t scratch[EG_OTA_HTTPS_BUFFER_BYTES], eg_ota_https_result_t *result);

#ifdef __cplusplus
}
#endif
