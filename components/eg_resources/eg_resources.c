#include "eg_resources.h"

uint64_t eg_resources_gpio_policy(uint64_t silicon, uint64_t assignable,
                                  uint64_t reserved, bool verified)
{
    return verified ? silicon & assignable & ~reserved : 0;
}

void eg_resources_init(eg_resources_t *r, const eg_resource_policy_t *policy)
{
    *r = (eg_resources_t){0};
    if (policy) r->policy = *policy;
}

static bool equal(eg_resource_key_t a, eg_resource_key_t b)
{
    return a.kind == b.kind && a.index == b.index;
}

static bool allowed(const eg_resources_t *r, eg_resource_key_t key)
{
    if (key.kind >= EG_RESOURCE_KIND_COUNT) return false;
    if (key.kind == EG_RESOURCE_GPIO)
        return key.index < 64 && (r->policy.gpio & (UINT64_C(1) << key.index));
    return key.index < 16 &&
           (r->policy.controllers[key.kind - 1] & (UINT16_C(1) << key.index));
}

static unsigned find(const eg_resources_t *r, eg_resource_key_t key)
{
    for (unsigned i = 0; i < r->count; ++i)
        if (equal(r->claims[i].key, key)) return i;
    return r->count;
}

uint8_t eg_resources_owner(const eg_resources_t *r, eg_resource_key_t key)
{
    const unsigned i = find(r, key);
    return i < r->count ? r->claims[i].owner : EG_RESOURCE_NO_OWNER;
}

static bool valid_batch(uint8_t owner, const eg_resource_key_t *keys, size_t count)
{
    if (owner >= EG_RESOURCE_OWNER_LIMIT || !keys || !count || count > EG_RESOURCE_LIMIT)
        return false;
    for (size_t i = 0; i < count; ++i)
        for (size_t j = 0; j < i; ++j)
            if (equal(keys[i], keys[j])) return false;
    return true;
}

bool eg_resources_claim(eg_resources_t *r, uint8_t owner,
                        const eg_resource_key_t *keys, size_t count)
{
    if (!valid_batch(owner, keys, count)) return false;
    unsigned needed = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!allowed(r, keys[i])) return false;
        const uint8_t current = eg_resources_owner(r, keys[i]);
        if (current == EG_RESOURCE_NO_OWNER) ++needed;
        else if (current != owner) return false;
    }
    if (needed > (unsigned)EG_RESOURCE_LIMIT - r->count) return false;
    for (size_t i = 0; i < count; ++i)
        if (eg_resources_owner(r, keys[i]) == EG_RESOURCE_NO_OWNER)
            r->claims[r->count++] = (eg_resource_claim_t){keys[i], owner};
    return true;
}

bool eg_resources_release(eg_resources_t *r, uint8_t owner,
                          const eg_resource_key_t *keys, size_t count)
{
    if (!valid_batch(owner, keys, count)) return false;
    for (size_t i = 0; i < count; ++i)
        if (eg_resources_owner(r, keys[i]) != owner) return false;
    for (size_t i = 0; i < count; ++i) {
        const unsigned slot = find(r, keys[i]);
        r->claims[slot] = r->claims[--r->count];
    }
    return true;
}

unsigned eg_resources_release_all(eg_resources_t *r, uint8_t owner)
{
    unsigned removed = 0;
    if (owner >= EG_RESOURCE_OWNER_LIMIT) return 0;
    for (unsigned i = 0; i < r->count;) {
        if (r->claims[i].owner == owner) {
            r->claims[i] = r->claims[--r->count];
            ++removed;
        } else ++i;
    }
    return removed;
}

bool eg_resources_owner_has_claims(const eg_resources_t *r, uint8_t owner)
{
    if (!r || owner>=EG_RESOURCE_OWNER_LIMIT) return false;
    for (unsigned i=0;i<r->count;++i)
        if (r->claims[i].owner==owner) return true;
    return false;
}
