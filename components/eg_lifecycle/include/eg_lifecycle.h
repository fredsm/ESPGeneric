#pragma once
#include <stddef.h>
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_MANAGER_LIMIT 24
#define EG_MANAGER_NONE UINT8_MAX
#define EG_MANAGER_BIT(id) (UINT32_C(1) << (id))
enum { EG_MANAGER_REQUIRED = 1, EG_MANAGER_BOOT = 2 };

typedef enum {
    EG_MANAGER_ABSENT, EG_MANAGER_IDLE, EG_MANAGER_ACTIVE,
    EG_MANAGER_FAILED, EG_MANAGER_BLOCKED, EG_MANAGER_STOPPED,
    EG_MANAGER_CLEANUP_FAILED, EG_MANAGER_RETAINED
} eg_manager_state_t;
typedef enum {
    EG_BOOT_NOT_STARTED, EG_BOOT_NORMAL, EG_BOOT_DEGRADED, EG_BOOT_SAFE
} eg_boot_mode_t;

typedef int32_t (*eg_manager_callback_t)(void);
typedef struct {
    const char *name;
    eg_manager_callback_t init, start, stop;
    uint32_t dependencies;
    uint8_t id, flags;
    /* Optional peers: order and retain on cleanup failure, but a failed
     * peer does not block initialization of an otherwise independent manager. */
    uint32_t optional_dependencies;
} eg_manager_t;

/* Caller-owned, zero allocation; descriptors must outlive the registry.
 * All calls belong to one task. Failed init must unwind its own resources;
 * stop must tolerate a failed start and clean successful init.
 * A cleanup failure retains transitive dependencies; never retry implicitly. */
typedef struct {
    const eg_manager_t *managers;
    eg_event_bus_t *events;
    int32_t errors[EG_MANAGER_LIMIT];
    uint8_t states[EG_MANAGER_LIMIT], order[EG_MANAGER_LIMIT];
    uint8_t count, mode;
    bool valid, busy, attempted;
} eg_lifecycle_t;

bool eg_lifecycle_init(eg_lifecycle_t *registry, const eg_manager_t *managers,
                       size_t count, eg_event_bus_t *events);
eg_boot_mode_t eg_lifecycle_boot(eg_lifecycle_t *registry, bool safe_requested);
bool eg_lifecycle_shutdown(eg_lifecycle_t *registry);

#ifdef __cplusplus
}
#endif
