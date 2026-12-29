#pragma once
#include "esp_err.h"
#include "eg_capabilities.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_OTA_COMPATIBILITY_BYTES 65
#define EG_OTA_SLOT_BYTES UINT32_C(0x100000)
#define EG_OTA_LAYOUT_VERSION 1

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
typedef struct {
    eg_capabilities_t *caps;
    eg_ota_status_t status;
} eg_ota_t;

/* Read-only discovery in normal boot, single owner task. Never writes flash,
 * changes boot selection, allocates memory, or starts a network/storage service. */
esp_err_t eg_ota_init(eg_ota_t *ota, eg_capabilities_t *caps);
esp_err_t eg_ota_shutdown(eg_ota_t *ota);
bool eg_ota_status(const eg_ota_t *ota, eg_ota_status_t *out);
eg_ota_identity_t eg_ota_identity(void);
/* Exact identity, safe inactive slot, and bounded nonempty length only.
 * No signature, image format or version/downgrade approval is implied. */
esp_err_t eg_ota_compatible(const eg_ota_t *ota, const eg_ota_candidate_t *candidate);

#ifdef __cplusplus
}
#endif
