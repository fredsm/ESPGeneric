#include "eg_capacity.h"

static bool valid(const eg_memory_pool_t *p)
{
    return p->total && p->free <= p->total && p->largest_free <= p->free;
}

bool eg_capacity_validate(eg_capacity_t *out, const eg_capacity_input_t *in,
                          const eg_memory_info_t *heap)
{
    if (!out || !in || !heap) return false;
    *out = (eg_capacity_t){0};
    const uint32_t mib = 1024u * 1024u;
    const uint32_t flash = in->flash_mb * mib;
    if (!flash || in->flash_bytes < flash || (in->exact_flash && in->flash_bytes != flash))
        out->faults |= EG_CAPACITY_FLASH;
    if (!valid(&heap->internal) || !heap->internal.largest_free)
        out->faults |= EG_CAPACITY_INTERNAL;
    else if (heap->internal.free <= in->internal_reserve)
        out->faults |= EG_CAPACITY_RESERVE;
    else out->internal = heap->internal.free - in->internal_reserve;

    if (!in->enabled_mb) {
        if (in->psram_bytes || heap->psram.total || in->psram_reserve)
            out->faults |= EG_CAPACITY_PSRAM;
    } else if ((in->exact_flash || in->installed_mb >= 0) && in->installed_mb != in->enabled_mb) {
        out->faults |= EG_CAPACITY_PSRAM;
    } else if (!in->psram_bytes && !heap->psram.total) {
        out->faults |= EG_CAPACITY_MISSING;
    } else if (in->psram_bytes != in->enabled_mb * mib ||
               !valid(&heap->psram) || heap->psram.total > in->psram_bytes) {
        out->faults |= EG_CAPACITY_PSRAM;
    } else if (heap->psram.free <= in->psram_reserve || !heap->psram.largest_free) {
        out->faults |= EG_CAPACITY_RESERVE;
    } else out->psram = heap->psram.free - in->psram_reserve;
    return !out->faults || (in->optional_psram && out->faults == EG_CAPACITY_MISSING);
}
