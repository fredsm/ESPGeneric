#include "eg_memory_arena.h"
#include "eg_features_generated.h"

#ifdef EG_MEMORY_INTERNAL_ROWS
enum { ROWS = EG_MEMORY_INTERNAL_ROWS + EG_MEMORY_PSRAM_ROWS };
static eg_budget_row_t rows[ROWS];
static eg_memory_block_t blocks[ROWS];
static eg_memory_arena_t arenas[2];

eg_memory_arena_t *eg_memory_service_pool(eg_budget_pool_id_t id)
{
    if (id != EG_POOL_INTERNAL && id != EG_POOL_PSRAM) return NULL;
    return arenas[id].table ? &arenas[id] : NULL;
}

eg_grant_result_t eg_memory_service_stop(void)
{
    if (arenas[0].pool.committed || arenas[1].pool.committed) return EG_GRANT_RETAINED;
    eg_memory_stop(&arenas[0]);
    eg_memory_stop(&arenas[1]);
    return EG_GRANT_OK;
}

eg_grant_result_t eg_memory_service_start(const eg_capacity_t *capacity)
{
    if (!capacity || (capacity->faults & ~EG_CAPACITY_MISSING)) return EG_GRANT_INVALID;
    if (arenas[0].table || arenas[1].table) return EG_GRANT_BUSY;
    for (unsigned id = EG_POOL_INTERNAL; id <= EG_POOL_PSRAM; ++id) {
        const bool ext = id == EG_POOL_PSRAM;
        size_t count = ext ? EG_MEMORY_PSRAM_ROWS : EG_MEMORY_INTERNAL_ROWS;
        if (!count) continue;
        size_t offset = ext ? EG_MEMORY_INTERNAL_ROWS : 0;
        eg_grant_result_t result = eg_memory_bind(&arenas[id], id,
            ext ? capacity->psram : capacity->internal,
            ext ? EG_MEMORY_PSRAM_RESERVE : EG_MEMORY_INTERNAL_RESERVE,
            1, &eg_budget_config[id], rows + offset, blocks + offset, count);
        if (result != EG_GRANT_OK) {
            eg_memory_service_stop();
            return result;
        }
    }
    return EG_GRANT_OK;
}
#endif
