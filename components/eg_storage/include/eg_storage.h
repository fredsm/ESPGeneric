#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed capacities; all storage belongs to the selected feature. */
#define EG_STORAGE_VOLUME_LIMIT 2
#define EG_STORAGE_NO_VOLUME UINT8_MAX
#define EG_STORAGE_HANDLE_LIMIT 4
#define EG_STORAGE_NO_OWNER UINT8_MAX

struct eg_fs_ops;

typedef enum {
    EG_STORAGE_FLASH = 1, EG_STORAGE_SDSPI, EG_STORAGE_SDMMC
} eg_storage_kind_t;

typedef enum {
    EG_STORAGE_READ = 1u, EG_STORAGE_WRITE = 2u, EG_STORAGE_REMOVABLE = 4u
} eg_storage_capability_t;

typedef enum {
    EG_VOLUME_UNAVAILABLE, EG_VOLUME_UNMOUNTED, EG_VOLUME_MOUNTING,
    EG_VOLUME_MOUNTED, EG_VOLUME_UNMOUNTING, EG_VOLUME_QUARANTINED, EG_VOLUME_FORMATTING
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
    const struct eg_fs_ops *filesystem; /* optional for mount-only providers */
    esp_err_t (*format)(void *context); /* optional; cleanup mandatory after every attempt */
} eg_storage_provider_t;

typedef struct {
    esp_err_t error, cleanup_error;
    uint8_t state;
    bool writable; /* true only while successfully mounted for write access */
} eg_volume_status_t;

/* Private bookkeeping: never access or modify these slots directly.
 * token zero is free; native handles never escape the service. */
typedef struct {
    uintptr_t native;
    uint32_t token;
    uint8_t volume, kind, mode, owner;
} eg_storage_handle_slot_t;

/* One initially zeroed instance, never copied, moved or reinitialized.
 * No worker, dynamic registry, heap or filesystem library. Providers own
 * native resources. The owning manager exclusively updates EG_CAP_STORAGE.
 * Its ready bit means at least one successfully mounted volume, not just
 * that this storage service was initialized. */
typedef struct {
    const eg_storage_provider_t *providers;
    eg_capabilities_t *capabilities;
    eg_event_bus_t *events; /* optional existing owner-task bus */
    eg_volume_status_t volumes[EG_STORAGE_VOLUME_LIMIT];
    eg_storage_handle_slot_t handles[EG_STORAGE_HANDLE_LIMIT];
    uint32_t last_token;
    uint8_t order[EG_STORAGE_VOLUME_LIMIT], count, mounted;
    bool initialized, running, busy;
} eg_storage_t;
#ifdef EG_INSPECTOR
/* The single UI owner observes only its bound service. No per-registry cost. */
typedef struct {
    eg_storage_t *service;
    uint32_t generation[EG_STORAGE_VOLUME_LIMIT],revision;
} eg_storage_watch_t;
extern eg_storage_watch_t *eg_storage_watch;
#endif

/* Empty registry is valid; no callbacks or mount during init.
 * The compiled software capability must exist and not already be ready. */
esp_err_t eg_storage_init(eg_storage_t *storage, const eg_storage_provider_t *providers,
                          size_t count, eg_capabilities_t *capabilities, eg_event_bus_t *events);
/* Enumerate by descriptor index (0..count-1); end returns NOT_FOUND.
 * Snapshot includes retained handles on quarantined volumes. No native
 * pointer or descriptor escapes. Read-only, including during dispatch. */
typedef struct {
    eg_volume_status_t status;
    uint8_t id, kind, capabilities, handles;
} eg_storage_volume_info_t;
esp_err_t eg_storage_volume_info(const eg_storage_t *storage, size_t index,
                                eg_storage_volume_info_t *info);

/* EG_EVENT_STORAGE_VOLUME: source=volume ID, detail=terminal eg_volume_state_t,
 * value=operation error (cleanup error for quarantine). Only accepted lifecycle
 * attempts publish, after state/ready commit. Best effort; query status for
 * current truth, including writable and both error codes. No media detection. */
const eg_volume_status_t *eg_storage_status(const eg_storage_t *storage, uint8_t id);
esp_err_t eg_storage_mount(eg_storage_t *storage, uint8_t id, bool writable);
/* Destructive, explicit confirmation required; only an unmounted writable
 * volume can be formatted. Always unwind; never mounts or retries implicitly. */
esp_err_t eg_storage_format(eg_storage_t *storage, uint8_t id, bool confirmed);
/* Explicit unmount refuses while any file or directory handle remains. */
esp_err_t eg_storage_unmount(eg_storage_t *storage, uint8_t id);
/* Close handles in reverse opening order per volume, then unmount in
 * reverse successful mount order. Attempt independent volumes even after a
 * failure, prohibit future mounts, retain and report uncertain cleanup.
 * Safe to call again; never retries a quarantined provider. */
esp_err_t eg_storage_shutdown(eg_storage_t *storage);

/* Owner-task only, pure conservative sleep admission; never stops a service. */
bool eg_storage_sleep_quiescent(const eg_storage_t *m);

#ifdef __cplusplus
}
#endif
