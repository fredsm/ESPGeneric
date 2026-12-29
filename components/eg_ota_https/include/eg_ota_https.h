#pragma once
#include "eg_ota.h"
#include "eg_network.h"

#ifdef __cplusplus
extern "C" {
#endif
#define EG_OTA_HTTPS_BUFFER_BYTES 1024u
#define EG_OTA_HTTPS_URL_MAX 512u
#define EG_OTA_HTTPS_CA_MAX 8192u

typedef struct {
    const char *manifest_url, *image_url;
    const char *ca;
    size_t ca_bytes; /* PEM including terminating NUL, or DER bytes */
} eg_ota_https_config_t;
typedef struct {
    uint32_t token, image_bytes, written_bytes;
    esp_err_t error, cleanup_error;
} eg_ota_https_result_t;

/* Explicit synchronous network owner-task operation. Caller reserves an
 * exclusive connection owner ID and supplies 1024 bytes of scratch (not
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
