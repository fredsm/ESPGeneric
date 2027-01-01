#pragma once
#include "eg_resource_contract.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EG_POOL_INTERNAL, EG_POOL_PSRAM, EG_POOL_STORAGE, EG_POOL_HANDLES,
    EG_POOL_QUEUE, EG_POOL_BUFFERS, EG_POOL_COUNT
} eg_budget_pool_id_t;

typedef struct {
    const char *name;
    uint64_t minimum, maximum;
    uint16_t category, member;
    uint8_t preferred_percent, priority;
    bool mandatory;
} eg_budget_rule_t;

typedef struct {
    const eg_budget_rule_t *rules;
    size_t count;
    eg_resource_class_t unit;
} eg_budget_table_t;
typedef eg_budget_table_t eg_budget_config_t[EG_POOL_COUNT];
/* Linked only for firmware profiles with configured pools. */
extern const eg_budget_config_t eg_budget_config;

/* Stable usable base, one provider quantity quantum. A zero base can yield
 * a positive minimum. Admission separately checks whether it fits. */
eg_grant_result_t eg_budget_bounds(const eg_budget_rule_t *rule, eg_resource_class_t unit,
    uint64_t base, uint64_t required, uint64_t quantum, eg_resource_bounds_t *out);

/* Exactly one row per table entry, in generated order. Member zero represents
 * direct category demand. A zero demand is inactive. Aggregate multiple runs
 * of the same tool before requesting. Keep live rows at fixed addresses. */
typedef struct {
    uint64_t demand, required;
    uint32_t operation;
    uint8_t owner;
    eg_resource_grant_t grant;
    /* Planner outputs. Valid on OK or BUSY. used is aggregate for category rows. */
    eg_resource_bounds_t bounds;
    uint64_t proposed, used;
    size_t parent;
} eg_budget_row_t;

/* One owner task, one complete table per independent pool. available is the
 * currently free quantity in addition to existing commitments. Re-evaluate
 * after confirmed release. BUSY reports a proposed redistribution only.
 * OK reserves new rows atomically. Confirm and finish via the grant contract. */
eg_grant_result_t eg_budget_admit(eg_resource_pool_t *pool, uint64_t available,
    uint64_t quantum, const eg_budget_table_t *table, eg_budget_row_t *rows, size_t count);

/* A backing provider may stage a complete transaction after preflight.
 * It must verify quiescence for every changed live row, roll back staging
 * on error, and never mutate grants, requests or the pool from the callback.
 * Success retires replaced tokens and issues fresh pending grants. */
typedef eg_grant_result_t (*eg_budget_stage_t)(void *context);
eg_grant_result_t eg_budget_exchange(eg_resource_pool_t *pool, uint64_t available,
    uint64_t quantum, const eg_budget_table_t *table, eg_budget_row_t *rows, size_t count,
    eg_budget_stage_t stage, void *context);

#ifdef __cplusplus
}
#endif
