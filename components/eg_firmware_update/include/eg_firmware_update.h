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
    bool *exit_requested; /* optional cooperative console exit after one-step update */
} eg_firmware_update_t;
typedef struct {uint16_t version[3];uint32_t image_bytes;uint8_t sha256[32];} eg_firmware_release_t;
/* Base URL only; appended filenames are fixed and bounded. No credentials,
 * fragments, queries, escapes, traversal or automatic source selection. */
bool eg_firmware_update_url_valid(const char *url);
esp_err_t eg_firmware_update_source(const eg_firmware_update_t *,const char *url);
esp_err_t eg_firmware_update_discover(const eg_firmware_update_t *,const char *ca,size_t ca_bytes,
                                      eg_firmware_release_t *);
/* Explicit strategy, no fallback. Successful return means activation and verified
 * restart selection, not installed/healthy. Caller shuts down before reboot. */
typedef enum { EG_FW_UPDATE_NONE=0, EG_FW_UPDATE_AB=1, EG_FW_UPDATE_SD=2, EG_FW_UPDATE_SINGLE=3 } eg_fw_update_method_t;
eg_fw_update_method_t eg_firmware_update_method(void);
esp_err_t eg_firmware_update_apply(const eg_firmware_update_t *,eg_fw_update_method_t);
/* Pure boot policy: all boot-required managers, valid configuration and
 * conservative free internal heap thresholds; no optional radio dependency. */
bool eg_firmware_update_health_sample(const eg_lifecycle_t *,const eg_config_state_t *,size_t free_bytes,size_t largest_bytes);
/* Native one-shot trial deadline, armed only with explicit persisted policy
 * and native PENDING_VERIFY. No resident timer on normal/manual boots. */
esp_err_t eg_firmware_trial_arm(void **guard);
esp_err_t eg_firmware_trial_disarm(void *guard);
bool eg_firmware_update_line(char *line,const eg_firmware_update_t *,bool *restart);

#ifdef __cplusplus
}
#endif
