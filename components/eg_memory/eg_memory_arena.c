#include "eg_memory_arena.h"
#include "esp_heap_caps.h"
#include <string.h>

#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
static void report(const eg_memory_arena_t *a)
{
    uint32_t owners=0;
    for(size_t i=0;i<a->table->count;++i){
        const eg_resource_grant_t *g=&a->rows[i].grant;
        if(g->amount)owners|=UINT32_C(1)<<g->token.subject.owner;
    }
    eg_work_memory((a->caps&MALLOC_CAP_SPIRAM)!=0,(uint32_t)a->pool.committed,owners);
}
#endif

static uint64_t min64(uint64_t a, uint64_t b) { return a < b ? a : b; }

/* Validate always-on floors without allocating workspaces for inactive tools. */
static bool fits(const eg_budget_table_t *t, size_t capacity, size_t quantum)
{
    uint64_t remaining = capacity;
    for (size_t i = 0; i < t->count;) {
        const eg_budget_rule_t *parent = &t->rules[i++];
        eg_resource_bounds_t b;
        if (parent->member || !parent->category ||
            eg_budget_bounds(parent, t->unit, capacity, 0, quantum, &b) != EG_GRANT_OK)
            return false;
        uint64_t children = 0;
        while (i < t->count && t->rules[i].member) {
            const eg_budget_rule_t *r = &t->rules[i++];
            eg_resource_bounds_t m;
            if (r->category != parent->category ||
                eg_budget_bounds(r, t->unit, b.target, 0, quantum, &m) != EG_GRANT_OK)
                return false;
            if (!r->mandatory) continue;
            if (m.minimum > b.maximum - children) return false;
            children += m.minimum;
        }
        if (!parent->mandatory && !children) continue;
        uint64_t floor = children > b.minimum ? children : b.minimum;
        if (floor > remaining) return false;
        remaining -= floor;
    }
    return true;
}

eg_grant_result_t eg_memory_bind(eg_memory_arena_t *a, eg_budget_pool_id_t id,
    size_t capacity, size_t reserve, size_t quantum, const eg_budget_table_t *table,
    eg_budget_row_t *rows, eg_memory_block_t *blocks, size_t count)
{
    if (!a || !rows || !blocks || !table || !table->rules || !count ||
        count != table->count || count > UINT16_MAX || !quantum ||
        table->unit != EG_RESOURCE_BYTES || (id != EG_POOL_INTERNAL && id != EG_POOL_PSRAM))
        return EG_GRANT_INVALID;
    if (a->table || a->pool.committed) return EG_GRANT_BUSY;
    if (!fits(table, capacity, quantum)) return EG_GRANT_UNAVAILABLE;
    *a = (eg_memory_arena_t){
        .pool = {.capacity = capacity, .unit = EG_RESOURCE_BYTES, .sequence = a->pool.sequence},
        .table = table, .rows = rows, .blocks = blocks, .reserve = reserve, .quantum = quantum,
        .caps = MALLOC_CAP_8BIT | (id == EG_POOL_INTERNAL ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM)
    };
    return EG_GRANT_OK;
}

static size_t room(const eg_memory_arena_t *a, size_t *largest)
{
    multi_heap_info_t info = {0};
    heap_caps_get_info(&info, a->caps);
    *largest = info.largest_free_block;
    return info.total_free_bytes > a->reserve ? info.total_free_bytes - a->reserve : 0;
}

static uint32_t caps(const eg_memory_arena_t *a, size_t i)
{
    return a->caps | (a->blocks[i].dma ? MALLOC_CAP_DMA : 0);
}

static size_t contiguous(const eg_memory_arena_t *a, size_t i)
{
    size_t largest;
    size_t available = room(a, &largest);
    if (a->blocks[i].dma) {
        multi_heap_info_t info = {0};
        heap_caps_get_info(&info, caps(a, i));
        largest = min64(largest, min64(info.largest_free_block, info.total_free_bytes));
    }
    return min64(available, largest);
}

static eg_grant_result_t stage(void *context)
{
    eg_memory_arena_t *a = context;
    for (size_t i = 0; i < a->table->count; ++i) {
        const eg_budget_row_t *r = &a->rows[i];
        if (r->grant.amount != r->proposed && r->grant.amount && !a->blocks[i].quiescent)
            return EG_GRANT_BUSY;
    }
    /* Allocate replacements before retiring anything. Both old and new
     * blocks must fit at the same time. Never simulate a successful realloc. */
    for (size_t i = 0; i < a->table->count; ++i) {
        eg_memory_block_t *b = &a->blocks[i];
        const eg_budget_row_t *r = &a->rows[i];
        if (!r->proposed || r->proposed == r->grant.amount) continue;
        if (r->proposed > contiguous(a, i)) return EG_GRANT_UNAVAILABLE;
        size_t alignment = b->alignment ? b->alignment : sizeof(void *);
        b->staged = heap_caps_aligned_alloc(alignment, (size_t)r->proposed, caps(a, i));
        if (!b->staged) return EG_GRANT_UNAVAILABLE;
        /* The allocator may consume extra bytes for metadata and alignment. */
        multi_heap_info_t after = {0};
        heap_caps_get_info(&after, a->caps);
        if (after.total_free_bytes < a->reserve) return EG_GRANT_UNAVAILABLE;
        if (b->data) memcpy(b->staged, b->data, (size_t)min64(r->proposed, r->grant.amount));
    }
    return EG_GRANT_OK;
}

eg_grant_result_t eg_memory_quiesce(eg_memory_arena_t *a, size_t i, eg_grant_token_t token)
{
    if (!a || !a->table || i >= a->table->count) return EG_GRANT_INVALID;
    eg_resource_grant_t *g = &a->rows[i].grant;
    eg_grant_result_t result = eg_grant_check(&a->pool, g, token);
    if (result != EG_GRANT_OK) return result;
    if (g->state != EG_GRANT_ACTIVE) return EG_GRANT_RETAINED;
    a->blocks[i].quiescent = true;
    return EG_GRANT_OK;
}

eg_grant_result_t eg_memory_apply(eg_memory_arena_t *a)
{
    if (!a || !a->table) return EG_GRANT_INVALID;
    size_t largest;
    size_t available = room(a, &largest);
    eg_grant_result_t result = EG_GRANT_OK;
    for (size_t i = 0; i < a->table->count; ++i) {
        eg_memory_block_t *b = &a->blocks[i];
        eg_budget_row_t *r = &a->rows[i];
        b->requested = r->demand;
        if (b->alignment && ((b->alignment & (b->alignment - 1)) ||
                             b->alignment < sizeof(void *))) result = EG_GRANT_INVALID;
        if (r->grant.state == EG_GRANT_UNCERTAIN) result = EG_GRANT_RETAINED;
        if (r->grant.state == EG_GRANT_PENDING) result = EG_GRANT_BUSY;
        if (r->grant.state == EG_GRANT_ACTIVE && !r->demand) result = EG_GRANT_INVALID;
        if (r->demand && !r->grant.amount) {
            size_t limit = contiguous(a, i);
            r->demand = min64(r->demand, limit);
            if (!r->demand && (r->required || a->table->rules[i].minimum))
                result = EG_GRANT_UNAVAILABLE;
        }
    }
    if (result == EG_GRANT_OK)
        result = eg_budget_exchange(&a->pool, available, a->quantum, a->table, a->rows,
                                    a->table->count, stage, a);
    for (size_t i = 0; i < a->table->count; ++i) {
        eg_memory_block_t *b = &a->blocks[i];
        eg_budget_row_t *r = &a->rows[i];
        r->demand = b->requested;
        b->quiescent = false;
        if (result == EG_GRANT_OK) {
            if (r->grant.state == EG_GRANT_PENDING) {
                /* Exact staged size and fresh token were preflighted together. */
                eg_grant_confirm(&a->pool, &r->grant, r->grant.token, r->grant.amount);
                if (b->data) heap_caps_free(b->data);
                b->data = b->staged;
            } else if (r->grant.state == EG_GRANT_EMPTY && b->data) {
                heap_caps_free(b->data);
                b->data = NULL;
            }
        } else if (b->staged) heap_caps_free(b->staged);
        b->staged = NULL;
    }
#ifdef EG_WORK_MONITOR
    if(result==EG_GRANT_OK)report(a);
    else eg_work_refused(EG_REFUSE_MEMORY);
#endif
    return result;
}

eg_grant_result_t eg_memory_release(eg_memory_arena_t *a, size_t i,
                                    eg_grant_token_t token, bool idle)
{
    if (!a || !a->table || i >= a->table->count) return EG_GRANT_INVALID;
    eg_grant_result_t result = eg_grant_finish(&a->pool, &a->rows[i].grant, token, idle);
    if (result == EG_GRANT_OK) {
        heap_caps_free(a->blocks[i].data);
        a->blocks[i] = (eg_memory_block_t){0};
        a->rows[i] = (eg_budget_row_t){0};
#ifdef EG_WORK_MONITOR
        report(a);
#endif
    }
    return result;
}

eg_grant_result_t eg_memory_stop(eg_memory_arena_t *a)
{
    if (!a) return EG_GRANT_INVALID;
    if (!a->table) return EG_GRANT_OK;
    if (a->pool.committed) return EG_GRANT_RETAINED;
    /* A failed or canceled attempt may have left unissued requests. */
    memset(a->rows, 0, a->table->count * sizeof(*a->rows));
    memset(a->blocks, 0, a->table->count * sizeof(*a->blocks));
    *a = (eg_memory_arena_t){.pool = {.sequence = a->pool.sequence}};
    return EG_GRANT_OK;
}
