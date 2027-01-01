#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_POWER_OWNER_LIMIT 24
typedef enum { EG_POWER_NORMAL, EG_POWER_SAVING, EG_POWER_PERFORMANCE } eg_power_profile_t;
enum {
    EG_POWER_REQUIRE_PERFORMANCE = 1u,
    EG_POWER_REQUIRE_NO_SLEEP = 2u,
    EG_POWER_REQUIRE_ALL = 3u
};
/* EG_EVENT_POWER_POLICY source; detail is effective profile, value is the
 * configured Power Saving boolean. A snapshot is always authoritative. */
enum { EG_POWER_EVENT_SETTING, EG_POWER_EVENT_REQUIREMENTS, EG_POWER_EVENT_STOP };

/* A bounded timer is mandatory even with GPIO wake. */
#define EG_POWER_SLEEP_MIN_US UINT64_C(100000)
#define EG_POWER_SLEEP_MAX_US UINT64_C(86400000000)
#define EG_POWER_WAKE_NO_GPIO UINT8_MAX
/* Internal policy constants, not user configuration or hardware guarantees. */
#define EG_POWER_IDLE_AFTER_US UINT64_C(5000000)
#define EG_POWER_IDLE_MAX_SLEEP_US UINT64_C(5000000)
#define EG_POWER_IDLE_WAKE_MARGIN_US UINT64_C(20000)
#define EG_POWER_NO_DEADLINE UINT64_MAX
typedef enum { EG_POWER_LIGHT_SLEEP, EG_POWER_DEEP_SLEEP } eg_power_sleep_mode_t;
typedef enum { EG_POWER_WAKE_NONE, EG_POWER_WAKE_TIMER, EG_POWER_WAKE_GPIO, EG_POWER_WAKE_OTHER } eg_power_wake_t;
/* Read-only admission reasons; zero means eligible at this instant, not a
 * reservation or a guarantee that the SDK will accept entry. */
enum {
    EG_POWER_BLOCK_BACKEND = 1u << 0, EG_POWER_BLOCK_STATE = 1u << 1,
    EG_POWER_BLOCK_CLOCK = 1u << 2, EG_POWER_BLOCK_HOLD = 1u << 3,
    EG_POWER_BLOCK_POLICY = 1u << 4, EG_POWER_BLOCK_CLEANUP = 1u << 5,
    EG_POWER_BLOCK_RESOURCES = 1u << 6, EG_POWER_BLOCK_UNCOORDINATED = 1u << 7,
    EG_POWER_BLOCK_CONNECTIVITY = 1u << 8, EG_POWER_BLOCK_NETWORK = 1u << 9,
    EG_POWER_BLOCK_STORAGE = 1u << 10, EG_POWER_BLOCK_LIFECYCLE = 1u << 11,
    EG_POWER_BLOCK_READY = 1u << 12, EG_POWER_BLOCK_BATTERY = 1u << 13,
    EG_POWER_BLOCK_PRESENTATION = 1u << 14, EG_POWER_BLOCK_TOOLS = 1u << 15
};
typedef uint16_t (*eg_power_sleep_guard_t)(void);
typedef struct {
    uint64_t timer_us;
    const char *wake_input; /* NULL or verified, unused board GPIO input ID; externally biased */
    eg_power_sleep_mode_t mode;
} eg_power_sleep_request_t;
typedef struct {
    uint64_t elapsed_us; /* measured uptime change for successful light sleep */
    esp_err_t entry_error, cleanup_error;
    uint8_t wake_reason, wake_gpio;
    bool resumed, elapsed_valid; /* elapsed_valid only on a monotonic light-sleep return */
} eg_power_sleep_result_t;

typedef struct {
    uint64_t timer_us; /* zero = no attempt; otherwise requested timer */
    eg_power_sleep_result_t sleep;
} eg_power_idle_result_t;

typedef struct {
    uint64_t last_activity_us, idle_us;
    uint32_t performance_owners, no_sleep_owners;
    uint16_t min_freq_mhz, max_freq_mhz; /* configured bounds, not instantaneous speed */
    uint8_t profile, native_locks;
    bool native_ready;
    uint8_t boot_wake_reason, boot_wake_gpio;
    bool sleep_bound, sleep_entry_available, sleep_cleanup_pending;
    bool power_saving, running, clock_valid, policy_allows_light_sleep;
} eg_power_status_t;

/* Boot-local, saturating counts of admitted transactions which returned.
 * Refused admission is visible in blockers, not counted as a native attempt.
 * Successful deep sleep resets the boot; boot wake remains separate. */
typedef struct {
    eg_power_sleep_result_t last;
    uint16_t attempts, resumes;
    uint8_t last_mode;
    bool last_automatic;
} eg_power_sleep_stats_t;

enum {
    EG_POWER_IDLE_BLOCK_ACTIVITY = 1u,
    EG_POWER_IDLE_BLOCK_EVENTS = 2u,
    EG_POWER_IDLE_BLOCK_DEADLINE = 4u
};
typedef struct {
    eg_power_status_t status;
    eg_power_sleep_stats_t sleep;
    uint64_t idle_timer_us; /* candidate, not a reservation */
    uint16_t light_blockers, deep_blockers;
    uint8_t idle_blockers; /* additional automatic-only conditions */
} eg_power_diag_t;

typedef struct {
    uint64_t last_activity_us;
    eg_power_sleep_stats_t stats;
    eg_capabilities_t *capabilities;
    eg_event_bus_t *events;
    uint32_t performance_owners, no_sleep_owners;
    struct esp_pm_lock *cpu_lock, *sleep_lock;
    eg_resources_t *sleep_resources;
    eg_power_sleep_guard_t sleep_guard;
    uint8_t native_locks, sleep_owner, sleep_pin, sleep_pending;
    uint8_t boot_wake_reason, boot_wake_gpio;
    bool initialized, running, power_saving, native_configured, sleep_busy, sleep_entry_available;
} eg_power_t;

/* Zero-initialize once. All APIs are owner-task only; no ISR/SDK callback
 * use. The existing boot-local monotonic uptime is the only clock.
 * Configure native DFS and two shared SDK locks once. No SDK automatic sleep,
 * timer objects, app tasks or settings writes. Native PM owns the lock allocations. */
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
#ifdef EG_WORK_MONITOR
/* Caller exclusively owns this power tag until the initial paint ends. */
esp_err_t eg_power_paint(eg_power_t *manager,unsigned owner,bool begin);
#endif
esp_err_t eg_power_activity(eg_power_t *manager);
/* Read-only even during event dispatch. policy_allows_light_sleep is only
 * a local policy gate: hardware, other managers and wake sources are NOT
 * checked here, and this must never be used alone to enter sleep. */
esp_err_t eg_power_status(const eg_power_t *manager, eg_power_status_t *out);
/* Bind the authoritative, boot-local resource registry once, before any sleep.
 * Capture the boot wake cause before any explicit light sleep changes it.
 * Safe boot never binds. Owner ID is reserved for this manager. */
esp_err_t eg_power_sleep_bind(eg_power_t *manager, eg_resources_t *resources, unsigned owner);
/* Bind the composition's authoritative peer check once, after resource bind.
 * Pure owner-task callback: no native resource operations, mutation, reentry or waiting. */
esp_err_t eg_power_sleep_set_guard(eg_power_t *manager, eg_power_sleep_guard_t guard);
uint16_t eg_power_sleep_blockers(const eg_power_t *manager, eg_power_sleep_mode_t mode);
/* Read-only boot-local snapshot. Pass the next absolute deadline, or
 * EG_POWER_NO_DEADLINE. Zero blockers and a nonzero candidate timer indicate
 * current eligibility only; SDK acceptance and actual wake are not promised. */
esp_err_t eg_power_diagnostics(const eg_power_t *manager, uint64_t earliest_due_us,
                               eg_power_diag_t *out);
/* Explicit owner-task operation: light requires Power Saving ON, deep requires
 * deliberate invocation and never returns on success. Both refuse any holds,
 * uncoordinated compositions, claimed resources or invalid clock. This service
 * exclusively owns timer/EXT1 wake configuration; never mix raw SDK sleep
 * calls. The GPIO must be externally biased and unused by any other code.
 * Return entry error first, otherwise cleanup error; result records both.
 * A clock regression on resume keeps the observed pre-entry activity floor;
 * resumed remains true, elapsed_valid is false and further sleep is inhibited
 * until the clock catches up.
 * Successful light sleep returns to the same task; successful deep sleep boots
 * anew. No implicit flush, disconnect, or shutdown. */
esp_err_t eg_power_sleep(eg_power_t *manager, const eg_power_sleep_request_t *request,
                         eg_power_sleep_result_t *result);
/* Cooperative idle boundary, only after the owner has drained runnable work
 * and events. earliest_due_us is the earliest absolute monotonic deadline of
 * ALL deferred work (including SDK users), or EG_POWER_NO_DEADLINE if none.
 * Power Saving ON, sufficient idle time and every existing sleep guard are
 * required. Timer-only light sleep, bounded and shortened before a deadline;
 * margin is best-effort, not a hard real-time guarantee. Never deep sleeps.
 * A normal no-op returns ESP_OK with timer_us=0. On an attempt the result
 * records native entry/cleanup and idle age restarts even on failure.
 * No background loop: caller must yield/wait for work or eligibility change,
 * not spin on a no-op, and must recheck work/deadlines after any return.
 * External asynchronous work without a known deadline/wake path must hold
 * NO_SLEEP or keep its manager nonquiescent; unknown work is not idle. */
esp_err_t eg_power_idle_step(eg_power_t *manager, uint64_t earliest_due_us,
                            eg_power_idle_result_t *result);
/* Current boot-only runtime: the existing main task has no application
 * dispatcher yet. Run only after normal boot and only for a supported,
 * quiescent composition with the persisted switch ON. Blocks using the
 * existing task delay between idle boundaries; returns on inhibition or
 * transaction error. No new task/timer, no console/PSRAM entry. Future
 * dispatchers replace this loop with their own deadline-aware idle_step. */
esp_err_t eg_power_run_idle(eg_power_t *manager);
/* Retry retained wake configuration/pin cleanup after an unexpected failure.
 * Further sleep and shutdown are denied while cleanup remains pending. */
esp_err_t eg_power_sleep_cleanup(eg_power_t *manager);
/* Refuse shutdown with outstanding holds; never silently revoke them.
 * Successful shutdown is terminal for this boot-local context. */
esp_err_t eg_power_shutdown(eg_power_t *manager);

#ifdef __cplusplus
}
#endif
