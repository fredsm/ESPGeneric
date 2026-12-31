#pragma once
#include "eg_ota.h"

#ifdef __cplusplus
extern "C" {
#endif
/* Small owner stacks can trade more partition reads for less scratch. */
#define EG_OTA_ACTIVATION_MIN_BYTES 256u
#define EG_OTA_ACTIVATION_BUFFER_BYTES 1024u

/* All calls trusted owner-task only. No implicit reboot, activation or
 * trial confirmation. Activation rehashes exactly the staged native bytes
 * with caller scratch, then selects the inactive slot for the next boot. */
esp_err_t eg_ota_activate(eg_ota_t *ota,uint32_t token,void *scratch,size_t capacity);
/* Cached, boot-local discovery; UNKNOWN is fail-closed. */
eg_ota_trial_t eg_ota_trial_status(const eg_ota_t *ota);
/* Only the running PENDING_VERIFY trial, with a trusted explicit health
 * decision (normal boot and application self-tests), may be confirmed. */
esp_err_t eg_ota_trial_accept(eg_ota_t *ota,bool healthy);
/* Reject a PENDING_VERIFY trial only if SDK confirms rollback possible.
 * Marks it invalid and selects the previous boot slot, WITHOUT reboot.
 * Caller must perform an orderly explicit restart; unconfirmed reset
 * also invokes the SDK bootloader rollback policy. */
esp_err_t eg_ota_trial_reject(eg_ota_t *ota);
/* Optional no-sleep callback, bound once after Power Manager startup. */
esp_err_t eg_ota_power_bind(eg_ota_t *ota,eg_ota_hold_t hold);
/* Pure cached peer guard; no flash reads or native power operations. */
bool eg_ota_sleep_quiescent(const eg_ota_t *ota);
#ifdef __cplusplus
}
#endif
