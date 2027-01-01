#pragma once
#ifdef EG_TOOL_MEMBERS
#include "eg_resource_contract.h"
#endif
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_TOOL_LIMIT 64
#define EG_TOOL_NONE UINT16_C(0)
#define EG_TOOL_NO_DEADLINE UINT64_MAX
#define EG_TOOL_MIN_STEP_US UINT64_C(1000)

typedef enum {
    EG_TOOL_GENERAL, EG_TOOL_SYSTEM, EG_TOOL_CONNECTIVITY, EG_TOOL_STORAGE,
    EG_TOOL_SENSORS, EG_TOOL_UTILITIES, EG_TOOL_MANAGEMENT, EG_TOOL_CATEGORY_COUNT
} eg_tool_category_t;

typedef enum { EG_TOOL_EXIT_COMPLETE, EG_TOOL_EXIT_CANCEL, EG_TOOL_EXIT_ERROR } eg_tool_exit_t;
enum { EG_TOOL_BACKGROUND = 1u }; /* explicit descriptor opt-in */

/* A successful callback either completes or supplies an absolute uptime
 * deadline (NO_DEADLINE = explicitly woken by owner task). Output starts
 * as NO_DEADLINE. Immediate/overdue work is deferred by >=1 ms. */
#define EG_TOOL_ARG_LIMIT 2
#define EG_TOOL_TEXT_LIMIT 48
typedef enum { EG_TOOL_VALUE_NONE, EG_TOOL_VALUE_BOOL, EG_TOOL_VALUE_I32,
               EG_TOOL_VALUE_U32, EG_TOOL_VALUE_TEXT } eg_tool_value_type_t;
typedef struct {
    union { uint32_t number; int32_t signed_number; const char *text; } value;
    uint8_t type;
} eg_tool_argument_t;
/* Scalar result, retained only until this slot is reused. TEXT is input-only. */
typedef struct { uint32_t value; uint8_t type; } eg_tool_result_t;
typedef struct { uint64_t due_us; eg_tool_result_t result; bool complete; } eg_tool_next_t;
typedef struct {
    const eg_tool_argument_t *arguments; /* borrowed during synchronous start only */
    uint16_t id;
    uint8_t argument_count;
    bool background;
} eg_tool_request_t;
typedef struct {
    esp_err_t (*start)(void *context, uint8_t owner, uint64_t now, const eg_tool_argument_t *arguments, size_t count, eg_tool_next_t *next);
    esp_err_t (*step)(void *context, uint8_t owner, uint64_t now, eg_tool_next_t *next);
    /* Called once even after failed start. Success confirms private hardware
     * and async callbacks stopped; scoped shared leases can then be retired. */
    esp_err_t (*stop)(void *context, uint8_t owner, eg_tool_exit_t reason);
    uint8_t argument_types[EG_TOOL_ARG_LIMIT]; /* exact positional schema, NONE terminates */
} eg_tool_ops_t;

/* Stable logical IDs, not hardware owner IDs. Descriptors, operations,
 * names and caller-owned contexts outlive this registry. Metadata-only
 * entries (ops=NULL) can be listed but not executed. may_be_inactive is an
 * explicit subset of required for capabilities the tool
 * can bring up itself. All other required capabilities must already be ready. */
typedef struct {
    const char *name;
    uint32_t required;
    uint16_t id;
    uint8_t category;
    uint8_t flags;
    const eg_tool_ops_t *ops;
    void *context;
    uint32_t may_be_inactive;
} eg_tool_descriptor_t;

typedef enum {
    EG_TOOL_UNAVAILABLE, EG_TOOL_NOT_COMPILED, EG_TOOL_UNSUPPORTED,
    EG_TOOL_NOT_CONFIGURED, EG_TOOL_MISSING_PROVIDER, EG_TOOL_INACTIVE,
    EG_TOOL_READY, EG_TOOL_DISABLED
} eg_tool_availability_t;

typedef enum {
    EG_TOOL_IDLE, EG_TOOL_STARTING, EG_TOOL_RUNNING, EG_TOOL_STOPPING,
    EG_TOOL_COMPLETED, EG_TOOL_CANCELLED, EG_TOOL_FAILED, EG_TOOL_CLEANUP_FAILED
} eg_tool_state_t;

typedef struct {
    uint64_t due_us;
    const eg_tool_descriptor_t *tool;
    esp_err_t error, cleanup_error;
    uint32_t token;
    eg_tool_result_t result;
    uint8_t state;
} eg_tool_slot_t;

typedef struct {
    uint64_t due_us;
    esp_err_t error, cleanup_error;
    uint32_t token;
    eg_tool_result_t result;
    uint16_t id;
    uint8_t state, owner;
} eg_tool_status_t;

/* A composition supplies exactly one foreground owner and optionally one
 * distinct reserved background owner/slot. Admit is pure and confirms no
 * stale shared leases. Retire closes/relinquishes ONLY this owner's leases
 * after private stop succeeds; failed cleanup must never be retried implicitly.
 * Binding and optional zeroed background storage outlive the runtime. */
typedef struct {
    esp_err_t (*admit)(void *context, uint8_t owner);
    esp_err_t (*retire)(void *context, uint8_t owner);
    void *context;
    void (*activity)(void *context); /* optional, best-effort idle timestamp */
    const eg_event_bus_t *events;
    eg_tool_slot_t *background;
    uint8_t foreground_owner, background_owner; /* NONE if no background */
    /* Optional pure admission/availability policy. No tool callbacks or writes.
     * Revision points to an owner-task policy value used only for UI redraw. */
    bool (*enabled)(void *context,uint16_t id);
    const uint32_t *policy_revision;
} eg_tool_binding_t;

typedef struct {
    const eg_tool_descriptor_t *catalog;
    eg_capabilities_t *capabilities;
    const eg_tool_binding_t *binding;
    eg_tool_slot_t foreground;
    uint64_t last_now;
    uint32_t sequence;
    uint8_t count;
    bool initialized, busy, closing;
#ifdef EG_TOOL_MEMBERS
    eg_resource_pool_t lanes;
    eg_resource_grant_t lane[2];
#endif
#ifdef EG_CPU_SLICE_US
    bool background_first;
#endif
} eg_tools_t;

/* Zero-initialize once. Single owner task; never call mutating APIs from a
 * tool/provider callback, event dispatch, SDK callback or ISR. No task,
 * allocation, queue, hardware startup or per-tool runtime at registration. */
bool eg_tools_init(eg_tools_t *manager, const eg_tool_descriptor_t *catalog,
                   size_t count, eg_capabilities_t *caps);
bool eg_tools_shutdown(eg_tools_t *manager);
size_t eg_tools_count(const eg_tools_t *manager);
const eg_tool_descriptor_t *eg_tools_at(const eg_tools_t *manager, size_t index);
const eg_tool_descriptor_t *eg_tools_find(const eg_tools_t *manager, uint16_t id);
eg_tool_availability_t eg_tools_availability(const eg_tools_t *manager, uint16_t id);
/* Explicit binding, once. Only metadata is usable before binding. */
esp_err_t eg_tools_bind(eg_tools_t *manager, const eg_tool_binding_t *binding);
/* Explicit start only, no preemption or duplicate active tool. Successful
 * terminal slots can be reused; cleanup-failed slots cannot. */
/* Accepted starts receive a nonzero boot-local token, even if start fails.
 * Rejected requests return token zero. Tokens never alias a later run. */
esp_err_t eg_tools_invoke(eg_tools_t *manager, const eg_tool_request_t *request,
                          uint64_t now, uint32_t *token);
bool eg_tools_query(const eg_tools_t *manager, uint32_t token, eg_tool_status_t *out);
esp_err_t eg_tools_cancel_run(eg_tools_t *manager, uint32_t token);
esp_err_t eg_tools_wake_run(eg_tools_t *manager, uint32_t token, uint64_t now);
esp_err_t eg_tools_start(eg_tools_t *manager, uint16_t id, bool background, uint64_t now);
esp_err_t eg_tools_cancel(eg_tools_t *manager, uint16_t id);
esp_err_t eg_tools_wake(eg_tools_t *manager, uint16_t id, uint64_t now);
/* Bounded cooperative boundary: at most one due step per active slot per
 * call; independent work continues after ordinary failure. now monotonic.
 * Caller waits until earliest deadline or external owner-task wake; no busy
 * poll. NO_DEADLINE also means no runnable work. */
esp_err_t eg_tools_pump(eg_tools_t *manager, uint64_t now);
/* Zero when an active run has lost required readiness or policy admission. */
uint64_t eg_tools_next_due(const eg_tools_t *manager);
bool eg_tools_status(const eg_tools_t *manager, bool background, eg_tool_status_t *out);
/* Pure conservative sleep admission, false during execution or quarantine. */
bool eg_tools_quiescent(const eg_tools_t *manager);

#ifdef __cplusplus
}
#endif
