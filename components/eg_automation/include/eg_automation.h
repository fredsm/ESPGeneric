#pragma once
#include "eg_tools.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_AUTOMATION_LIMIT 8
#define EG_AUTOMATION_NAME_MAX 23
#define EG_AUTOMATION_NO_DEADLINE UINT64_MAX
#define EG_AUTOMATION_NONE UINT8_MAX

#define EG_AUTOMATION_BOOT_GRACE_US UINT64_C(2000000)
#define EG_AUTOMATION_MAX_DELAY_S UINT32_C(2592000)
#define EG_AUTOMATION_DEFAULT_TIMEOUT_S 30
#define EG_AUTOMATION_MAX_TIMEOUT_S 600
/* Same supported UTC range as the optional Stage 8 Time Service. */
#define EG_AUTOMATION_UTC_MIN_US UINT64_C(946684800000000)
#define EG_AUTOMATION_UTC_END_US UINT64_C(4102444800000000)

typedef enum {
    EG_AUTOMATION_MANUAL, EG_AUTOMATION_BOOT, EG_AUTOMATION_DELAYED,
    EG_AUTOMATION_INTERVAL, EG_AUTOMATION_CALENDAR, EG_AUTOMATION_EVENT
} eg_automation_trigger_t;
/* Event source/detail wildcard. Event type must be a declared nonzero
 * event; compare signed value (ANY ignores value). */
#define EG_AUTOMATION_EVENT_ANY UINT8_MAX
typedef enum {
    EG_AUTO_EVENT_ANY, EG_AUTO_EVENT_EQ, EG_AUTO_EVENT_NE,
    EG_AUTO_EVENT_LT, EG_AUTO_EVENT_LE, EG_AUTO_EVENT_GT, EG_AUTO_EVENT_GE
} eg_automation_event_op_t;
typedef enum {
    EG_AUTO_IDLE, EG_AUTO_ARMED, EG_AUTO_PENDING, EG_AUTO_CLAIMED,
    EG_AUTO_COMPLETED, EG_AUTO_FAILED
} eg_automation_state_t;

/* For TEXT, value is an offset into the rule's shared NUL-terminated
 * text storage, not a pointer. Scalar values follow the Tool Manager.
 * Both arguments together may use at most EG_TOOL_TEXT_LIMIT bytes. */
typedef struct {
    uint32_t value;
    uint8_t type;
} eg_automation_argument_t;

typedef struct {
    eg_automation_argument_t arguments[EG_TOOL_ARG_LIMIT];
    char name[EG_AUTOMATION_NAME_MAX+1];
    char text[EG_TOOL_TEXT_LIMIT+1];
    uint32_t initial_delay_s, interval_s; /* EVENT: delay, cooldown (0 = 1 s) */
    uint32_t required_ready; /* all selected capability bits must be ready */
    int32_t event_value;
    uint16_t id, tool_id, utc_minute; /* 0..1439 */
    uint16_t timeout_s; /* zero = default; no unlimited runs */
    uint8_t weekdays; /* Sunday bit 0 .. Saturday bit 6 */
    uint8_t argument_count, trigger, enabled;
    uint8_t event_type, event_source, event_detail, event_op;
} eg_automation_rule_t;

typedef enum {
    EG_AUTO_OUTCOME_NONE, EG_AUTO_OUTCOME_SUCCESS, EG_AUTO_OUTCOME_FAILED,
    EG_AUTO_OUTCOME_SKIPPED, EG_AUTO_OUTCOME_CANCELLED, EG_AUTO_OUTCOME_TIMEOUT,
    EG_AUTO_OUTCOME_CLEANUP_FAILED, EG_AUTO_OUTCOME_LOST
} eg_automation_outcome_t;

/* Last settled occurrence per rule, independent of its next schedule. */
typedef struct {
    eg_tool_result_t result; /* published only for successful execution */
    uint32_t token;
    esp_err_t error, cleanup_error;
    uint8_t outcome;
} eg_automation_result_t;

typedef struct {
    uint64_t due_us;
    eg_automation_rule_t rule;
    eg_automation_result_t last; /* terminal token/error; active token is manager sequence */
    uint8_t state;
    bool activated, exhausted;
    uint8_t ignore_events; /* pre-configuration FIFO boundary */
} eg_automation_slot_t;

typedef struct {
    uint64_t due_us;
    uint32_t token;
    esp_err_t error;
    uint16_t id;
    uint8_t state;
    bool enabled, global_enabled, quarantined;
    uint32_t tool_token; /* exact background run, only while owned */
    uint64_t timeout_us; /* absolute monotonic deadline or NO_DEADLINE */
    eg_automation_result_t last;
} eg_automation_status_t;

typedef struct {
    eg_automation_slot_t slots[EG_AUTOMATION_LIMIT];
    uint64_t last_now, boot_ready_us, utc_us, utc_sample_us, timeout_us;
    eg_tools_t *tools;
    eg_capabilities_t *caps;
    eg_event_bus_t *events;
    uint32_t utc_floor_minute; /* high-water mark across clock corrections */
    uint32_t sequence, tool_token;
    uint8_t active, cursor, count, event_count, event_latches;
    bool initialized, enabled, started, cancel_requested, quarantined;
} eg_automation_t;

/* Zero-initialize once. Same owner task as tools; no callbacks, ISR,
 * event dispatch mutation (except the internal event latch), task, heap
 * allocation, or native timer.
 * Init is inert: empty catalog, global OFF, no armed occurrences. */
esp_err_t eg_automation_init(eg_automation_t *,eg_tools_t *,eg_capabilities_t *,eg_event_bus_t *);
esp_err_t eg_automation_shutdown(eg_automation_t *);
size_t eg_automation_count(const eg_automation_t *);
bool eg_automation_read(const eg_automation_t *,uint16_t id,eg_automation_rule_t *);
/* Enumerate occupied slots in bounded order (not stable across edits). */
bool eg_automation_at(const eg_automation_t *,size_t ordinal,eg_automation_rule_t *);
bool eg_automation_status(const eg_automation_t *,uint16_t id,eg_automation_status_t *);
/* Insert/update a nonzero stable ID. Copies value-only configuration;
 * rejects invalid schema, unknown/metadata-only tools, full catalog,
 * or edits/removal of the claimed item. A successful edit disarms it.
 * The first event rule acquires one existing bus subscription, failing
 * transactionally if no bus/slot; the last releases it. */
esp_err_t eg_automation_put(eg_automation_t *,const eg_automation_rule_t *);
esp_err_t eg_automation_remove(eg_automation_t *,uint16_t id);
/* Disabling either gate discards unclaimed occurrences. A claimed
 * occurrence stays retained until its exact token is finished; the bridge
 * latches cancellation of its own run, never another owner. */
esp_err_t eg_automation_set_enabled(eg_automation_t *,bool enabled);
esp_err_t eg_automation_set_rule_enabled(eg_automation_t *,uint16_t id,bool enabled);
/* Explicit absolute monotonic deadline (now <= due < NO_DEADLINE).
 * Repeated arms coalesce: do not move an existing occurrence or add a
 * second one while pending/claimed. Only manual rules accept explicit arms. */
esp_err_t eg_automation_arm(eg_automation_t *,uint16_t id,uint64_t now,uint64_t due);
/* Owner calls once after boot/restore; starts 2 s startup grace. Boot
 * rules are armed only if both gates are enabled at this boundary.
 * Delayed/interval rules activate on start or first subsequent enabled pump.
 * The optional owner dispatcher calls these APIs. */
esp_err_t eg_automation_start(eg_automation_t *,uint64_t now);
/* Monotonic-only pump also invalidates any previous UTC observation.
 * UTC pump accepts a trusted contemporaneous epoch in microseconds, or 0
 * for unavailable. Calendar uses UTC weekdays/minutes, no catch-up;
 * first observation and clock corrections skip the current minute. */
esp_err_t eg_automation_pump(eg_automation_t *,uint64_t now);
esp_err_t eg_automation_pump_time(eg_automation_t *,uint64_t now,uint64_t utc_us);
uint64_t eg_automation_next_due(const eg_automation_t *);
/* Claim one due candidate, round-robin across slots. Never executes a
 * tool; the bridge rechecks explicit unattended eligibility,
 * typed arguments, availability and resource admission. Copy out the
 * rule; tokens are boot-local, nonzero, and never reused on restart. */
esp_err_t eg_automation_claim(eg_automation_t *,eg_automation_rule_t *,uint32_t *token);
/* Low-level claim completion only; cannot release a bridged tool run. */
esp_err_t eg_automation_finish(eg_automation_t *,uint32_t token,esp_err_t error);
/* Owner-task bridge: pump trigger policies; reconcile/cancel an exact owned
 * background token, or admit at most one pending occurrence via Tool Manager.
 * The owner still pumps eg_tools separately (call service before and after
 * that pump; harvest before reuse of the background slot). No other tool
 * gets advanced or cancelled here. Ordinary run outcomes are in status.last.
 * utc_us=0 means unavailable. Timeout is cooperative, not callback preemption. */
esp_err_t eg_automation_service(eg_automation_t *,uint64_t now,uint64_t utc_us);
/* Latch cancellation by exact automation token, handled at next service.
 * Disabling either gate also latches cancellation, even if re-enabled. */
esp_err_t eg_automation_cancel_run(eg_automation_t *,uint32_t token);
/* Conservative explicit-sleep predicate; deadline-aware dispatch uses its own gate. */
bool eg_automation_quiescent(const eg_automation_t *);

#ifdef __cplusplus
}
#endif
