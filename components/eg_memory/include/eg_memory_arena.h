#pragma once
#include "eg_resource_budget.h"
#include "eg_capacity.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void *data, *staged;
    size_t alignment;
    bool dma, quiescent;
    uint64_t requested;
} eg_memory_block_t;

typedef struct {
    eg_resource_pool_t pool;
    const eg_budget_table_t *table;
    eg_budget_row_t *rows;
    eg_memory_block_t *blocks;
    size_t reserve, quantum;
    uint32_t caps;
} eg_memory_arena_t;

/* One arena per independent byte heap. Zero-initialize all caller storage.
 * capacity already excludes reserve. Preserve stable addresses for this boot. */
eg_grant_result_t eg_memory_bind(eg_memory_arena_t *arena, eg_budget_pool_id_t id,
    size_t capacity, size_t reserve, size_t quantum, const eg_budget_table_t *table,
    eg_budget_row_t *rows, eg_memory_block_t *blocks, size_t count);

/* Set an inactive row's demand, required, owner, operation and its block's
 * alignment (zero = natural) and DMA capability before applying the batch.
 * For live rows change demand only. A caller must quiesce every affected
 * owner before replacement. Permissions expire on every apply attempt. */
eg_grant_result_t eg_memory_quiesce(eg_memory_arena_t *arena, size_t index, eg_grant_token_t token);
eg_grant_result_t eg_memory_apply(eg_memory_arena_t *arena);

/* Save tokens by value. A false idle indication retains backing and freezes
 * admission until the owner can prove completion with the original token. */
eg_grant_result_t eg_memory_release(eg_memory_arena_t *arena, size_t index,
    eg_grant_token_t token, bool idle);
eg_grant_result_t eg_memory_stop(eg_memory_arena_t *arena);

/* M_RESOURCES owns the configured arenas. No heap discovery or allocation
 * is needed to store the generated rows. */
eg_grant_result_t eg_memory_service_start(const eg_capacity_t *capacity);
eg_memory_arena_t *eg_memory_service_pool(eg_budget_pool_id_t id);
eg_grant_result_t eg_memory_service_stop(void);

#ifdef __cplusplus
}
#endif
