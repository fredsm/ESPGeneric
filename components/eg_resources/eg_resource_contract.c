#include "eg_resource_contract.h"

static bool scalar(eg_resource_class_t unit)
{
    return unit == EG_RESOURCE_BYTES || unit == EG_RESOURCE_COUNT;
}

static bool valid_pool(const eg_resource_pool_t *pool)
{
    return pool && scalar(pool->unit) && pool->observed <= pool->committed &&
           pool->committed <= pool->capacity;
}

eg_grant_result_t eg_grant_reserve(eg_resource_pool_t *pool, eg_resource_grant_t *slot,
    eg_resource_subject_t subject, const eg_resource_bounds_t *bounds, uint64_t amount)
{
    if (!valid_pool(pool) || !slot || !bounds || bounds->unit != pool->unit ||
        subject.owner >= EG_RESOURCE_OWNER_LIMIT || !subject.category || !subject.operation)
        return EG_GRANT_INVALID;
    if (slot->state != EG_GRANT_EMPTY) return EG_GRANT_BUSY;
    const uint64_t q = bounds->quantum;
    if (!q || bounds->required > bounds->minimum || bounds->minimum > bounds->target ||
        bounds->target > bounds->maximum || bounds->minimum % q || bounds->target % q ||
        bounds->maximum % q || !amount || amount % q || amount < bounds->minimum ||
        amount > bounds->maximum)
        return EG_GRANT_INVALID;
    if (amount > pool->capacity - pool->committed) return EG_GRANT_UNAVAILABLE;
    if (pool->sequence == UINT32_MAX) return EG_GRANT_EXHAUSTED;

    *slot = (eg_resource_grant_t){
        .token = {.pool = pool, .slot = slot, .sequence = ++pool->sequence, .subject = subject},
        .amount = amount, .minimum = bounds->minimum, .quantum = q, .state = EG_GRANT_PENDING
    };
    pool->committed += amount;
    return EG_GRANT_OK;
}

eg_grant_result_t eg_grant_check(const eg_resource_pool_t *pool, const eg_resource_grant_t *slot,
                               eg_grant_token_t token)
{
    if (!valid_pool(pool) || !slot) return EG_GRANT_INVALID;
    const eg_resource_subject_t *s = &slot->token.subject;
    if (slot->state == EG_GRANT_EMPTY || !token.sequence || token.pool != pool ||
        slot->token.pool != pool || token.slot != slot || slot->token.slot != slot ||
        token.sequence != slot->token.sequence ||
        token.subject.owner != s->owner || token.subject.category != s->category ||
        token.subject.member != s->member || token.subject.operation != s->operation)
        return EG_GRANT_STALE;
    if (!slot->quantum || !slot->amount || slot->amount > pool->committed ||
        slot->observed > pool->observed || slot->observed > slot->amount ||
        slot->amount - slot->observed > pool->committed - pool->observed)
        return EG_GRANT_INVALID;
    return EG_GRANT_OK;
}

eg_grant_result_t eg_grant_confirm(eg_resource_pool_t *pool, eg_resource_grant_t *slot,
    eg_grant_token_t token, uint64_t observed)
{
    eg_grant_result_t result = eg_grant_check(pool, slot, token);
    if (result != EG_GRANT_OK) return result;
    if (slot->state != EG_GRANT_PENDING) return EG_GRANT_BUSY;
    if (!observed || observed < slot->minimum || observed > slot->amount ||
        observed % slot->quantum || observed > pool->committed - pool->observed)
        return EG_GRANT_INVALID;
    pool->observed += observed;
    slot->observed = observed;
    slot->state = EG_GRANT_ACTIVE;
    return EG_GRANT_OK;
}

eg_grant_result_t eg_grant_finish(eg_resource_pool_t *pool, eg_resource_grant_t *slot,
    eg_grant_token_t token, bool released)
{
    eg_grant_result_t result = eg_grant_check(pool, slot, token);
    if (result != EG_GRANT_OK) return result;
    if (!released) {
        slot->state = EG_GRANT_UNCERTAIN;
        return EG_GRANT_RETAINED;
    }
    pool->committed -= slot->amount;
    pool->observed -= slot->observed;
    *slot = (eg_resource_grant_t){0};
    return EG_GRANT_OK;
}

eg_grant_result_t eg_resource_window_budget(const eg_resource_window_t *window,
    uint64_t now_us, uint64_t *budget_us)
{
    if (!budget_us) return EG_GRANT_INVALID;
    *budget_us = 0;
    if (!window || !window->quantum_us || window->deadline_us <= window->start_us)
        return EG_GRANT_INVALID;
    if (now_us < window->start_us || now_us >= window->deadline_us)
        return EG_GRANT_UNAVAILABLE;
    uint64_t remaining = window->deadline_us - now_us;
    *budget_us = remaining < window->quantum_us ? remaining : window->quantum_us;
    return EG_GRANT_OK;
}
