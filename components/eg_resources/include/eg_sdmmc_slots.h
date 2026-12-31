#pragma once
#include "eg_resources.h"

/* Single lifecycle owner. Slot 0 is SD memory, slot 1 is SDIO. This policy
 * does not start either provider. Callers must quiesce traffic and sample
 * the SDK host state before and after each serialized slot transition.
 * A failed init_slot must never decrement the other slot's SDK refcount. */
typedef struct {
    eg_resources_t *registry;
    uint8_t active, pending, owners[2];
    bool stopping, uncertain;
} eg_sdmmc_slots_t;

static inline bool eg_sdmmc_matches(uint8_t mask, bool initialized, unsigned count)
{
    return initialized == (mask != 0) && count == (unsigned)((mask & 1u) + ((mask >> 1) & 1u));
}

static inline bool eg_sdmmc_owned(const eg_sdmmc_slots_t *s, const eg_resources_t *r)
{
    for (uint8_t i = 0; i < 2; ++i) {
        eg_resource_key_t key = {EG_RESOURCE_SDMMC, i};
        uint8_t expected = ((s->active | s->pending) & (1u << i)) ? s->owners[i] : EG_RESOURCE_NO_OWNER;
        if (eg_resources_owner(r, key) != expected) return false;
    }
    return true;
}

static inline bool eg_sdmmc_begin(eg_sdmmc_slots_t *s, eg_resources_t *r, uint8_t owner,
                                  unsigned slot, bool stop, bool initialized, unsigned count)
{
    if (!s || !r || slot > 1 || owner >= EG_RESOURCE_OWNER_LIMIT || s->pending || s->uncertain)
        return false;
    uint8_t bit = (uint8_t)(1u << slot);
    if (!!(s->active & bit) != stop) return false;
    if (s->registry && s->registry != r) return false;
    if (!eg_sdmmc_matches(s->active, initialized, count) || !eg_sdmmc_owned(s, r)) {
        if (s->active) s->uncertain = true;
        return false;
    }
    eg_resource_key_t key = {EG_RESOURCE_SDMMC, (uint8_t)slot};
    uint8_t held = eg_resources_owner(r, key);
    if (stop) {
        if (held != owner) return false;
    } else if (held != EG_RESOURCE_NO_OWNER || !eg_resources_claim(r, owner, &key, 1)) {
        return false;
    }
    s->pending = bit;
    s->owners[slot] = owner;
    s->registry = r;
    s->stopping = stop;
    return true;
}

/* Pass success only after the native operation has completed. A failed
 * start is reversible only with independent proof of native rollback.
 * A count alone cannot establish that pads and DMA were released. */
static inline bool eg_sdmmc_finish(eg_sdmmc_slots_t *s, eg_resources_t *r, uint8_t owner,
                                   unsigned slot, bool success, bool rolled_back,
                                   bool initialized, unsigned count)
{
    if (!s || !r || r != s->registry || slot > 1 || s->pending != (1u << slot) ||
        owner != s->owners[slot] || s->uncertain)
        return false;
    eg_resource_key_t key = {EG_RESOURCE_SDMMC, (uint8_t)slot};
    uint8_t next = success ? (uint8_t)(s->active ^ s->pending) : s->active;
    if ((!success && (s->stopping || !rolled_back)) ||
        !eg_sdmmc_matches(next, initialized, count) ||
        !eg_sdmmc_owned(s, r) ||
        ((s->stopping || !success) && !eg_resources_release(r, owner, &key, 1))) {
        s->uncertain = true;
        return false;
    }
    s->active = next;
    s->pending = 0;
    if (!next) s->registry = NULL;
    return success;
}
