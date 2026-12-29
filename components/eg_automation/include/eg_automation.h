#pragma once
#include "eg_tools.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_AUTOMATION_LIMIT 8
#define EG_AUTOMATION_NAME_MAX 23
#define EG_AUTOMATION_NO_DEADLINE UINT64_MAX
#define EG_AUTOMATION_NONE UINT8_MAX

/* 9A-9C: only explicit owner requests. Boot/interval/calendar/event
 * trigger adapters and unattended tool admission are separate stages. */
typedef enum { EG_AUTOMATION_MANUAL } eg_automation_trigger_t;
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
    uint16_t id, tool_id;
    uint8_t argument_count, trigger, enabled;
} eg_automation_rule_t;

typedef struct {
    eg_automation_rule_t rule;
    uint64_t due_us;
    uint32_t token;
    esp_err_t error;
    uint8_t state;
} eg_automation_slot_t;

typedef struct {
    uint64_t due_us;
    uint32_t token;
    esp_err_t error;
    uint16_t id;
    uint8_t state;
    bool enabled, global_enabled;
} eg_automation_status_t;

typedef struct {
    eg_automation_slot_t slots[EG_AUTOMATION_LIMIT];
    eg_tools_t *tools;
    eg_capabilities_t *caps;
    const eg_event_bus_t *events;
    uint64_t last_now;
    uint32_t sequence;
    uint8_t active, cursor, count;
    bool initialized, enabled;
} eg_automation_t;

/* Zero-initialize once. Same owner task as tools; no callbacks, ISR,
 * event dispatch mutation, task, heap allocation, or native timer.
 * Init is inert: empty catalog, global OFF, no armed occurrences. */
esp_err_t eg_automation_init(eg_automation_t *,eg_tools_t *,eg_capabilities_t *,const eg_event_bus_t *);
esp_err_t eg_automation_shutdown(eg_automation_t *);
size_t eg_automation_count(const eg_automation_t *);
bool eg_automation_read(const eg_automation_t *,uint16_t id,eg_automation_rule_t *);
/* Enumerate occupied slots in bounded order (not stable across edits). */
bool eg_automation_at(const eg_automation_t *,size_t ordinal,eg_automation_rule_t *);
bool eg_automation_status(const eg_automation_t *,uint16_t id,eg_automation_status_t *);
/* Insert/update a nonzero stable ID. Copies value-only configuration;
 * rejects invalid schema, unknown/metadata-only tools, full catalog,
 * or edits/removal of the claimed item. A successful edit disarms it. */
esp_err_t eg_automation_put(eg_automation_t *,const eg_automation_rule_t *);
esp_err_t eg_automation_remove(eg_automation_t *,uint16_t id);
/* Disabling either gate discards unclaimed occurrences. A claimed
 * occurrence stays retained until its exact token is finished; future
 * tool bridge is responsible for cancellation, never another owner. */
esp_err_t eg_automation_set_enabled(eg_automation_t *,bool enabled);
esp_err_t eg_automation_set_rule_enabled(eg_automation_t *,uint16_t id,bool enabled);
/* Explicit absolute monotonic deadline (now <= due < NO_DEADLINE).
 * Repeated arms coalesce: do not move an existing occurrence or add a
 * second one while pending/claimed. No automatic trigger semantics yet. */
esp_err_t eg_automation_arm(eg_automation_t *,uint16_t id,uint64_t now,uint64_t due);
esp_err_t eg_automation_pump(eg_automation_t *,uint64_t now);
uint64_t eg_automation_next_due(const eg_automation_t *);
/* Claim one due candidate, round-robin across slots. Never executes a
 * tool; the future bridge must recheck explicit unattended eligibility,
 * typed arguments, availability and resource admission. Copy out the
 * rule; tokens are boot-local, nonzero, and never reused on restart. */
esp_err_t eg_automation_claim(eg_automation_t *,eg_automation_rule_t *,uint32_t *token);
esp_err_t eg_automation_finish(eg_automation_t *,uint32_t token,esp_err_t error);
/* Conservative until deadline-aware power coordination is implemented. */
bool eg_automation_quiescent(const eg_automation_t *);

#ifdef __cplusplus
}
#endif
