#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_MANAGEMENT_LIMIT 32
#define EG_MANAGEMENT_BYTES 64

typedef enum {
    EG_MGMT_SYSTEM, EG_MGMT_CONFIG, EG_MGMT_CONNECTIVITY, EG_MGMT_STORAGE,
    EG_MGMT_POWER, EG_MGMT_TOOLS, EG_MGMT_PERIPHERALS, EG_MGMT_ADDONS,
    EG_MGMT_AUTOMATION, /* trusted local owner only; excluded from remote auth mask */
    EG_MGMT_OTA, /* trusted local only, never included in remote auth mask */
    EG_MGMT_GROUP_COUNT
} eg_management_group_t;
#define EG_MGMT_GROUP(group) (UINT16_C(1) << (group))
#define EG_MGMT_ALL_GROUPS ((UINT16_C(1) << EG_MGMT_GROUP_COUNT)-1u)

typedef enum { EG_MGMT_READ, EG_MGMT_WRITE } eg_management_access_t;
/* LOCAL is an internal trusted firmware caller, NOT a network identity.
 * Remote admission is deliberately unavailable until authentication exists. */
typedef enum { EG_MGMT_LOCAL, EG_MGMT_REMOTE } eg_management_source_t;
typedef enum {
    EG_MGMT_OK, EG_MGMT_INVALID, EG_MGMT_NOT_READY, EG_MGMT_NOT_FOUND,
    EG_MGMT_DENIED, EG_MGMT_BUSY, EG_MGMT_UNAVAILABLE, EG_MGMT_EXHAUSTED,
    EG_MGMT_HANDLER_ERROR, EG_MGMT_CANCELLED
} eg_management_code_t;
typedef enum {
    EG_MGMT_EMPTY, EG_MGMT_PENDING, EG_MGMT_RUNNING, EG_MGMT_COMPLETE
} eg_management_state_t;
typedef struct {
    uint8_t bytes[EG_MANAGEMENT_BYTES];
    uint8_t length;
} eg_management_value_t;
typedef struct {
    uint16_t read_groups, write_groups;
    bool enabled;
} eg_management_policy_t;

/* Handler executes once on the owner task. Request bytes are borrowed only
 * during the call; output starts zeroed. No re-entry, blocking wait for the
 * owner, retained pointers or direct hardware ownership. Long operation
 * requests delegate to the authoritative manager and return its token. */
typedef esp_err_t (*eg_management_handler_t)(void *context, const uint8_t *request,
    size_t length, eg_management_value_t *output);
typedef struct {
    const char *name;
    eg_management_handler_t handle;
    void *context;
    uint32_t required;
    uint16_t id;
    uint8_t group, access, request_size, response_max;
} eg_management_operation_t;
typedef struct {
    uint32_t token;
    esp_err_t handler_error;
    uint16_t operation;
    uint8_t state, code;
    eg_management_value_t value;
} eg_management_result_t;

typedef struct {
    const eg_management_operation_t *catalog;
    eg_capabilities_t *caps;
    const eg_event_bus_t *events;
    /* Private payload holds input until completion. Read via eg_management_query. */
    eg_management_result_t result;
    eg_management_policy_t policy;
    uint32_t sequence;
    uint8_t count;
    bool initialized, busy;
} eg_management_t;

/* Zero-init caller-owned state. Catalog/context must outlive this instance.
 * All functions are single-owner-task only, not ISR or transport callbacks.
 * Caller buffers must not alias this context. No implicit operations,
 * allocation, scheduler or authentication. */
eg_management_code_t eg_management_init(eg_management_t *, const eg_management_operation_t *,
    size_t count, eg_capabilities_t *, const eg_event_bus_t *);
eg_management_code_t eg_management_shutdown(eg_management_t *);
size_t eg_management_count(const eg_management_t *);
const eg_management_operation_t *eg_management_at(const eg_management_t *, size_t);
const eg_management_operation_t *eg_management_find(const eg_management_t *, uint16_t);
eg_management_code_t eg_management_availability(const eg_management_t *, uint16_t,
    eg_management_source_t);
eg_management_code_t eg_management_set_policy(eg_management_t *, eg_management_policy_t);
eg_management_code_t eg_management_submit(eg_management_t *, eg_management_source_t,
    uint16_t operation, const void *data, size_t length, uint32_t *token);
/* Pump executes at most one pending operation. Admission is checked again
 * before dispatch. Terminal results are retained until next accepted request.
 * Successful submit copies input; rejected submit returns token zero. */
eg_management_code_t eg_management_pump(eg_management_t *);
bool eg_management_query(const eg_management_t *, uint32_t, eg_management_result_t *);
eg_management_code_t eg_management_cancel(eg_management_t *, uint32_t);
bool eg_management_quiescent(const eg_management_t *);

/* Stable operation 1: existing four capability masks, encoded explicitly
 * as four little-endian u32 values (silicon, board, compiled, ready).
 * This is an internal contract, not a network wire API. */
#define EG_MGMT_OP_CAPABILITIES UINT16_C(1)
esp_err_t eg_management_capabilities(void *, const uint8_t *, size_t, eg_management_value_t *);

#ifdef __cplusplus
}
#endif
