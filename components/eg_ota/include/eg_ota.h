#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_OTA_COMPATIBILITY_BYTES 65
#define EG_OTA_SLOT_BYTES UINT32_C(0x100000)
#define EG_OTA_LAYOUT_VERSION 1
#define EG_OTA_CHUNK_MAX 4096u
#define EG_OTA_WRITE_ALIGNMENT 16u

/* Immutable build identity, not an authenticity assertion. Candidate metadata
 * is bounded and must be authenticated separately before any future write. */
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
    uint32_t flash_bytes, slot_bytes;
    uint8_t running_slot, boot_slot, inactive_slot;
} eg_ota_status_t;
typedef enum {
    EG_OTA_IDLE, EG_OTA_WRITING, EG_OTA_STAGED, EG_OTA_CANCELLED,
    EG_OTA_FAILED, EG_OTA_QUARANTINED
} eg_ota_state_t;
typedef struct {
    uint32_t token, image_bytes, written_bytes;
    esp_err_t error, cleanup_error;
    uint8_t state;
} eg_ota_progress_t;
/* Private caller-owned bookkeeping. Initially zero; never copy or modify.
 * The boot-local sequence is retained on shutdown/reinit to reject stale tokens. */
typedef struct {
    eg_capabilities_t *caps;
    eg_ota_status_t status;
    eg_ota_progress_t progress;
    uint32_t sequence, native_handle;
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

/* Trusted owner-only staging API. No authentication or activation is implied.
 * Reserve one boot-local token; native flash begin is deferred until a valid
 * first chunk. Invalid chunk offsets/lengths do not advance the session.
 * First chunk must contain the complete native header. Non-final chunks must
 * be 16-byte aligned; max chunk 4096. Buffer is borrowed for the call only. */
esp_err_t eg_ota_begin(eg_ota_t *ota, const eg_ota_candidate_t *candidate, uint32_t *token);
esp_err_t eg_ota_write(eg_ota_t *ota, uint32_t token, uint32_t offset, const void *data, size_t length);
/* Finish requires the exact advertised byte count and native image validation;
 * incomplete finish aborts. STAGED means structurally valid, not authenticated. */
esp_err_t eg_ota_finish(eg_ota_t *ota, uint32_t token);
esp_err_t eg_ota_cancel(eg_ota_t *ota, uint32_t token);
/* Readable even after readiness is lost/cleanup quarantined. */
bool eg_ota_progress(const eg_ota_t *ota, eg_ota_progress_t *out);

#ifdef __cplusplus
}
#endif
