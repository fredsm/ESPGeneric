#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_POWER_OWNER_LIMIT 16
typedef enum { EG_POWER_NORMAL, EG_POWER_SAVING, EG_POWER_PERFORMANCE } eg_power_profile_t;
enum {
    EG_POWER_REQUIRE_PERFORMANCE = 1u,
    EG_POWER_REQUIRE_NO_SLEEP = 2u,
    EG_POWER_REQUIRE_ALL = 3u
};
/* EG_EVENT_POWER_POLICY source; detail is effective profile, value is the
 * configured Power Saving boolean. A snapshot is always authoritative. */
enum { EG_POWER_EVENT_SETTING, EG_POWER_EVENT_REQUIREMENTS, EG_POWER_EVENT_STOP };

typedef struct {
    uint64_t last_activity_us, idle_us;
    uint16_t performance_owners, no_sleep_owners;
    uint16_t min_freq_mhz, max_freq_mhz; /* configured bounds, not instantaneous speed */
    uint8_t profile, native_locks;
    bool native_ready;
    bool power_saving, running, clock_valid, policy_allows_light_sleep;
} eg_power_status_t;

typedef struct {
    uint64_t last_activity_us;
    eg_capabilities_t *capabilities;
    eg_event_bus_t *events;
    uint16_t performance_owners, no_sleep_owners;
    struct esp_pm_lock *cpu_lock, *sleep_lock;
    uint8_t native_locks;
    bool initialized, running, power_saving, native_configured;
} eg_power_t;

/* Zero-initialize once. All APIs are owner-task only; no ISR/SDK callback
 * use. The existing boot-local monotonic uptime is the only clock.
 * Configure native DFS and two shared SDK locks once. No automatic sleep,
 * timers, app tasks or settings writes. Native PM owns the lock allocations. */
esp_err_t eg_power_init(eg_power_t *manager, eg_capabilities_t *caps, eg_event_bus_t *events);
/* The only user preference. Performance is never a configurable setting.
 * OFF = Normal; ON = Power Saving, unless performance is temporarily held. */
esp_err_t eg_power_set_saving(eg_power_t *manager, bool enabled);
/* Add/remove the requested bits independently, idempotently (not refcounts).
 * Performance also inhibits light sleep, without changing the NO_SLEEP mask.
 * Owner IDs are cooperative labels, with one holder per ID and requirement. */
esp_err_t eg_power_request(eg_power_t *manager, unsigned owner, unsigned requirements);
esp_err_t eg_power_release(eg_power_t *manager, unsigned owner, unsigned requirements);
/* Mark activity explicitly; no periodic sampling, event or timer. Actual
 * policy/ownership transitions also reset the activity timestamp. */
esp_err_t eg_power_activity(eg_power_t *manager);
/* Read-only even during event dispatch. policy_allows_light_sleep is only
 * a local policy gate: hardware, other managers and wake sources are NOT
 * checked here, and this must never be used alone to enter sleep. */
esp_err_t eg_power_status(const eg_power_t *manager, eg_power_status_t *out);
/* Refuse shutdown with outstanding holds; never silently revoke them.
 * Successful shutdown is terminal for this boot-local context. */
esp_err_t eg_power_shutdown(eg_power_t *manager);

#ifdef __cplusplus
}
#endif
