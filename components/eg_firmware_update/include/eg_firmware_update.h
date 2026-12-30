#pragma once
#include "eg_firmware.h"
#include "eg_network.h"
#include "eg_config_firmware_url.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_firmware_t *firmware;
    eg_network_t *network;
    const eg_lifecycle_t *lifecycle;
    const eg_config_state_t *config;
    unsigned owner;
    void *sd_storage; /* optional eg_storage_t, only used by firmware-sd builds */
} eg_firmware_update_t;
typedef struct {uint16_t version[3];uint32_t image_bytes;uint8_t sha256[32];} eg_firmware_release_t;
/* Base URL only; appended filenames are fixed and bounded. No credentials,
 * fragments, queries, escapes, traversal or automatic source selection. */
bool eg_firmware_update_url_valid(const char *url);
esp_err_t eg_firmware_update_source(const eg_firmware_update_t *,const char *url);
esp_err_t eg_firmware_update_discover(const eg_firmware_update_t *,const char *ca,size_t ca_bytes,
                                      eg_firmware_release_t *);
bool eg_firmware_update_line(char *line,const eg_firmware_update_t *,bool *restart);

#ifdef __cplusplus
}
#endif
