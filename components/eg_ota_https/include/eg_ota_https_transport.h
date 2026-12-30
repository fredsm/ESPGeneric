#pragma once
#include "eg_network.h"
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define EG_FIRMWARE_MANIFEST_BYTES 148u
#define EG_OTA_HTTPS_BUFFER_BYTES 1024u
#define EG_OTA_HTTPS_URL_MAX 512u
#define EG_OTA_HTTPS_CA_MAX 8192u

typedef struct {
    const char *manifest_url, *image_url;
    const char *ca;
    size_t ca_bytes; /* PEM including terminating NUL, or DER bytes */
    bool borrow_lease; /* explicit: caller already owns this exact owner/kind and releases it */
} eg_ota_https_config_t;

/* Transport only: caller MUST authenticate and admit the returned manifest.
 * No image request, flash writer, redirect or autonomous connection. */
esp_err_t eg_ota_https_fetch_manifest(eg_network_t *,unsigned kind,unsigned owner,
    const eg_ota_https_config_t *,uint8_t manifest[EG_FIRMWARE_MANIFEST_BYTES]);

/* Stream one exact image from the configured authenticated transport. The
 * trusted caller must first authenticate the manifest and validate the sink.
 * No flash or filesystem operations here. */
typedef esp_err_t (*eg_ota_https_sink_t)(void *,const uint8_t *,size_t);
esp_err_t eg_ota_https_stream_image(eg_network_t *,unsigned kind,unsigned owner,
    const eg_ota_https_config_t *,uint32_t bytes,uint8_t scratch[EG_OTA_HTTPS_BUFFER_BYTES],
    eg_ota_https_sink_t,void *);

#ifdef __cplusplus
}
#endif
