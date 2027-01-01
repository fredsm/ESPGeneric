#pragma once
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Boot-local, single owner task. No SDK calls, allocation or global registry.
 * Bytes and counts use the scalar contract below. Time uses a monotonic window.
 * Exclusive devices retain eg_resource_key_t and eg_resources_claim/release. */
typedef enum {
    EG_RESOURCE_BYTES = 1, EG_RESOURCE_COUNT, EG_RESOURCE_TIME, EG_RESOURCE_EXCLUSIVE
} eg_resource_class_t;

typedef enum {
    EG_GRANT_OK, EG_GRANT_INVALID, EG_GRANT_BUSY, EG_GRANT_UNAVAILABLE,
    EG_GRANT_STALE, EG_GRANT_EXHAUSTED, EG_GRANT_RETAINED
} eg_grant_result_t;

typedef struct {
    uint32_t operation; /* nonzero run or service generation */
    uint16_t category, member; /* category nonzero, member zero for direct category use */
    uint8_t owner; /* existing lifecycle owner, including owner zero */
} eg_resource_subject_t;

/* Resolved amounts in bytes or whole items, never percentages. The provider
 * supplies the technical floor and quantum. Target is advisory. */
typedef struct {
    uint64_t minimum, target, maximum;
    uint64_t required, quantum;
    eg_resource_class_t unit;
} eg_resource_bounds_t;

/* One instance per independent pool. Initialize capacity and unit once with
 * remaining fields zero. Capacity excludes protected reserves. Keep addresses
 * stable, never copy/reset a live pool or slot, and use only these functions
 * to change accounting. observed is last confirmed use, possibly incomplete
 * while cleanup is uncertain. Never add observed to committed. */
typedef struct {
    uint64_t capacity, committed, observed;
    uint32_t sequence;
    eg_resource_class_t unit;
} eg_resource_pool_t;

typedef struct eg_resource_grant eg_resource_grant_t;
typedef struct {
    const eg_resource_pool_t *pool;
    const eg_resource_grant_t *slot;
    uint32_t sequence;
    eg_resource_subject_t subject;
} eg_grant_token_t;

typedef enum {
    EG_GRANT_EMPTY, EG_GRANT_PENDING, EG_GRANT_ACTIVE, EG_GRANT_UNCERTAIN
} eg_grant_state_t;

struct eg_resource_grant {
    eg_grant_token_t token;
    uint64_t amount, observed, minimum, quantum;
    eg_grant_state_t state;
};

/* Zero-initialize the caller-owned slot. Reserve a positive amount before
 * acquiring backing storage. On success copy slot->token by value for all
 * subsequent calls. A disabled optional consumer simply makes no request.
 * These checks enforce a single pool, not category scheduling or borrowing. */
eg_grant_result_t eg_grant_reserve(eg_resource_pool_t *pool, eg_resource_grant_t *slot,
    eg_resource_subject_t subject, const eg_resource_bounds_t *bounds, uint64_t amount);
/* Validate a saved owner token before touching its backing. */
eg_grant_result_t eg_grant_check(const eg_resource_pool_t *pool, const eg_resource_grant_t *slot,
    eg_grant_token_t token);
/* Confirm usable backing once. If this fails the caller must unwind any
 * partial native work and finish the pending grant. */
eg_grant_result_t eg_grant_confirm(eg_resource_pool_t *pool, eg_resource_grant_t *slot,
    eg_grant_token_t token, uint64_t observed);
/* Pass true only after a verified rollback, successful release or proof
 * nothing was acquired. False freezes the charge until cleanup is verified. */
eg_grant_result_t eg_grant_finish(eg_resource_pool_t *pool, eg_resource_grant_t *slot,
    eg_grant_token_t token, bool released);

/* Absolute monotonic microseconds within one boot. A window is half-open.
 * Quanta are cooperative upper bounds, not real-time guarantees. */
typedef struct {
    uint64_t start_us, deadline_us, quantum_us;
} eg_resource_window_t;

eg_grant_result_t eg_resource_window_budget(const eg_resource_window_t *window,
    uint64_t now_us, uint64_t *budget_us);

#ifdef __cplusplus
}
#endif
