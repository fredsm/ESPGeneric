#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed at two for Stage 2A–2C. All storage belongs to the selected feature. */
#define EG_STORAGE_VOLUME_LIMIT 2
#define EG_STORAGE_NO_VOLUME UINT8_MAX

typedef enum {
    EG_STORAGE_FLASH = 1, EG_STORAGE_SDSPI, EG_STORAGE_SDMMC
} eg_storage_kind_t;

typedef enum {
    EG_STORAGE_READ = 1u, EG_STORAGE_WRITE = 2u, EG_STORAGE_REMOVABLE = 4u
} eg_storage_capability_t;

typedef enum {
    EG_VOLUME_UNAVAILABLE, EG_VOLUME_UNMOUNTED, EG_VOLUME_MOUNTING,
    EG_VOLUME_MOUNTED, EG_VOLUME_UNMOUNTING, EG_VOLUME_QUARANTINED
} eg_volume_state_t;

/* Synchronous callbacks on the manager's single owner task, no lifecycle
 * re-entry. Mount may leave partial state on failure; unmount is mandatory
 * and must safely unwind every attempted mount. ESP_OK from unmount confirms
 * that ALL provider resources are released. No automatic format or retry.
 * A provider must enforce the requested access mode (or fail without use). */
typedef struct {
    esp_err_t (*mount)(void *context, bool writable);
    esp_err_t (*unmount)(void *context);
} eg_storage_ops_t;

/* Immutable, caller-owned descriptors and contexts outlive the manager.
 * Numeric volume IDs are stable within a selected board/build. 255 is reserved.
 * Capabilities are provider declarations, not detection of present media. */
typedef struct {
    const eg_storage_ops_t *ops;
    void *context;
    uint8_t id, kind, capabilities;
} eg_storage_provider_t;

typedef struct {
    esp_err_t error, cleanup_error;
    uint8_t state;
    bool writable; /* true only while successfully mounted for write access */
} eg_volume_status_t;

/* One initially zeroed instance, never copied, moved or reinitialized.
 * No worker, dynamic registry, heap or filesystem library. Providers own
 * native resources. The owning manager exclusively updates EG_CAP_STORAGE.
 * Its ready bit means at least one successfully mounted volume, not just
 * that this storage service was initialized. */
typedef struct {
    const eg_storage_provider_t *providers;
    eg_capabilities_t *capabilities;
    eg_volume_status_t volumes[EG_STORAGE_VOLUME_LIMIT];
    uint8_t order[EG_STORAGE_VOLUME_LIMIT], count, mounted;
    bool initialized, running, busy;
} eg_storage_t;

/* Empty registry is valid; no callbacks or mount during init.
 * The compiled software capability must exist and not already be ready. */
esp_err_t eg_storage_init(eg_storage_t *storage, const eg_storage_provider_t *providers,
                          size_t count, eg_capabilities_t *capabilities);
const eg_volume_status_t *eg_storage_status(const eg_storage_t *storage, uint8_t id);
esp_err_t eg_storage_mount(eg_storage_t *storage, uint8_t id, bool writable);
esp_err_t eg_storage_unmount(eg_storage_t *storage, uint8_t id);
/* Reverse successful mount order, attempt independent volumes even after a
 * failure, prohibit future mounts, retain and report uncertain cleanup.
 * Safe to call again; never retries a quarantined provider. */
esp_err_t eg_storage_shutdown(eg_storage_t *storage);

#ifdef __cplusplus
}
#endif
