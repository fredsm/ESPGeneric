#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "mbedtls/sha256.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_OTA_COMPATIBILITY_BYTES 65
#ifdef EG_LAYOUT_SLOT
#define EG_OTA_SLOT_BYTES EG_LAYOUT_SLOT
#else
#define EG_OTA_SLOT_BYTES UINT32_C(0x100000)
#define EG_LAYOUT_ALTERNATE 0x220000u
#define EG_LAYOUT_CONFIG 0x110000u
#define EG_LAYOUT_OTADATA 0x213000u
#define EG_LAYOUT_DATA 0x113000u
#define EG_LAYOUT_DATA_BYTES 0x100000u
#define EG_LAYOUT_END 0x320000u
#endif
#define EG_OTA_LAYOUT_VERSION 1
#define EG_OTA_CHUNK_MAX 4096u
#define EG_OTA_WRITE_ALIGNMENT 16u
#define EG_OTA_MANIFEST_SIGNED_BYTES 84u
#define EG_OTA_MANIFEST_BYTES 148u

/* Immutable build identity; candidate compatibility alone cannot authorize writes. */
typedef struct {
    const char *target, *board, *variant, *version, *compatibility;
    uint8_t layout_version;
} eg_ota_identity_t;
typedef struct {
    char compatibility[EG_OTA_COMPATIBILITY_BYTES];
    uint32_t image_bytes;
    uint8_t layout_version;
} eg_ota_candidate_t;
typedef struct {
    eg_ota_candidate_t candidate;
    uint16_t version[3];
    uint8_t sha256[32];
} eg_ota_manifest_info_t;
typedef struct {
    uint32_t flash_bytes, slot_bytes;
    uint8_t running_slot, boot_slot, inactive_slot;
} eg_ota_status_t;
typedef enum {
    EG_OTA_IDLE, EG_OTA_WRITING, EG_OTA_STAGED, EG_OTA_CANCELLED,
    EG_OTA_FAILED, EG_OTA_QUARANTINED, EG_OTA_ACTIVATED, EG_OTA_ROLLBACK_SELECTED
} eg_ota_state_t;
typedef struct {
    uint32_t token, image_bytes, written_bytes;
    esp_err_t error, cleanup_error;
    uint8_t state;
} eg_ota_progress_t;
/* Cached native boot state (only populated by ota-activation selection). */
typedef enum { EG_OTA_TRIAL_UNKNOWN, EG_OTA_TRIAL_VALID,
               EG_OTA_TRIAL_PENDING, EG_OTA_TRIAL_REJECTED } eg_ota_trial_t;
typedef esp_err_t (*eg_ota_hold_t)(bool acquire);
/* Private caller-owned bookkeeping. Initially zero; never copy or modify.
 * The boot-local sequence is retained on shutdown/reinit to reject stale tokens. */
typedef struct {
    eg_capabilities_t *caps;
    eg_ota_status_t status;
    eg_ota_progress_t progress;
    uint32_t sequence, native_handle;
    mbedtls_sha256_context hash;
    uint8_t expected_hash[32];
    uint16_t expected_version[3];
    eg_ota_hold_t hold; /* optional, owner-task power coordination */
    uint8_t trial;
    bool hash_active,held;
} eg_ota_t;

/* Normal-boot discovery is read-only. All APIs are single owner task;
 * no autonomous work, transport, boot selection or reboot. */
esp_err_t eg_ota_init(eg_ota_t *ota, eg_capabilities_t *caps);
esp_err_t eg_ota_shutdown(eg_ota_t *ota);
bool eg_ota_status(const eg_ota_t *ota, eg_ota_status_t *out);
eg_ota_identity_t eg_ota_identity(void);
/* Exact identity, safe inactive slot, and bounded nonempty length only.
 * No signature, image format or version/downgrade approval is implied. */
esp_err_t eg_ota_compatible(const eg_ota_t *ota, const eg_ota_candidate_t *candidate);

/* Read-only authenticated admission for a fixed 148-byte wire manifest.
 * Strictly newer canonical MAJOR.MINOR.PATCH; signature uses the compiled
 * deployment trust anchor. No unsigned/caller-key override. */
esp_err_t eg_ota_manifest_check(const eg_ota_t *ota,const uint8_t *manifest,size_t length,
                                eg_ota_manifest_info_t *out);
/* The same authenticated manifest is required on every begin. No flash
 * operation until the first header passes validation. All chunks have
 * 16-byte aligned lengths, max 4096; buffer borrowed for the call only. */
esp_err_t eg_ota_begin(eg_ota_t *ota,const uint8_t *manifest,size_t length,uint32_t *token);
esp_err_t eg_ota_write(eg_ota_t *ota, uint32_t token, uint32_t offset, const void *data, size_t length);
/* Finish requires the exact advertised byte count and native image validation;
 * incomplete finish aborts. STAGED means authenticated and native-validated,
 * but never selected for boot by the staging API. */
esp_err_t eg_ota_finish(eg_ota_t *ota, uint32_t token);
esp_err_t eg_ota_cancel(eg_ota_t *ota, uint32_t token);
/* Readable even after readiness is lost/cleanup quarantined. */
bool eg_ota_progress(const eg_ota_t *ota, eg_ota_progress_t *out);

#ifdef __cplusplus
}
#endif
