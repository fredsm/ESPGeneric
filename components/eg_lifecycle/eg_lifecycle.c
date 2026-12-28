#include "eg_lifecycle.h"

static void transition(eg_lifecycle_t *r, uint8_t id, eg_manager_state_t state,
                       int32_t error)
{
    r->states[id] = state;
    r->errors[id] = error;
    if (r->events) {
        eg_events_post(r->events, (eg_event_t){EG_EVENT_MANAGER_STATE, id, state, error});
        eg_events_dispatch(r->events, EG_EVENT_CAPACITY);
    }
}

bool eg_lifecycle_init(eg_lifecycle_t *r, const eg_manager_t *m,
                       size_t count, eg_event_bus_t *events)
{
    *r = (eg_lifecycle_t){.events = events};
    if (!m || !count || count > EG_MANAGER_LIMIT) return false;
    uint32_t known = 0, required = 0, enabled = 0;
    for (size_t i = 0; i < count; ++i) {
        const eg_manager_t *d = &m[i];
        if (d->id >= EG_MANAGER_LIMIT || !d->name || !d->name[0] ||
            (d->flags & ~(EG_MANAGER_REQUIRED | EG_MANAGER_BOOT)) ||
            (known & EG_MANAGER_BIT(d->id))) return false;
        const uint32_t bit = EG_MANAGER_BIT(d->id);
        known |= bit;
        if (d->flags & EG_MANAGER_REQUIRED) required |= bit;
        if (d->flags & (EG_MANAGER_REQUIRED | EG_MANAGER_BOOT)) enabled |= bit;
    }
    for (size_t i = 0; i < count; ++i) {
        const eg_manager_t *d = &m[i];
        const uint32_t all=d->dependencies|d->optional_dependencies;
        if ((all & ~known) || (d->dependencies & d->optional_dependencies) ||
            ((d->flags & EG_MANAGER_REQUIRED) && (all & ~required)) ||
            ((d->flags & (EG_MANAGER_REQUIRED | EG_MANAGER_BOOT)) &&
             (all & ~enabled))) return false;
    }
    uint32_t placed = 0;
    for (size_t n = 0; n < count; ++n) {
        size_t i = 0;
        for (; i < count; ++i)
            if (!(placed & EG_MANAGER_BIT(m[i].id)) &&
                !((m[i].dependencies|m[i].optional_dependencies) & ~placed)) break;
        if (i == count) return false; /* self-dependency or cycle */
        r->order[n] = (uint8_t)i;
        placed |= EG_MANAGER_BIT(m[i].id);
    }
    for (size_t i = 0; i < count; ++i) r->states[m[i].id] = EG_MANAGER_IDLE;
    r->managers = m;
    r->count = (uint8_t)count;
    r->valid = true;
    return true;
}

static bool stop_active(eg_lifecycle_t *r)
{
    bool ok = true;
    uint32_t retained = 0;
    /* Reverse topological traversal propagates the protection mask before
     * reaching any dependency. Failed cleanup may still be using resources. */
    for (unsigned n = r->count; n > 0; --n) {
        const eg_manager_t *d = &r->managers[r->order[n - 1]];
        const uint8_t state = r->states[d->id];
        if (state == EG_MANAGER_CLEANUP_FAILED || state == EG_MANAGER_RETAINED) {
            retained |= d->dependencies|d->optional_dependencies;
            ok = false;
            continue;
        }
        if (state != EG_MANAGER_ACTIVE) continue;
        if (retained & EG_MANAGER_BIT(d->id)) {
            retained |= d->dependencies|d->optional_dependencies;
            transition(r, d->id, EG_MANAGER_RETAINED, 0);
            ok = false;
            continue;
        }
        const int32_t error = d->stop ? d->stop() : 0;
        transition(r, d->id, error ? EG_MANAGER_CLEANUP_FAILED : EG_MANAGER_STOPPED, error);
        if (error) {
            retained |= d->dependencies|d->optional_dependencies;
            ok = false;
        }
    }
    return ok;
}

static bool dependencies_active(const eg_lifecycle_t *r, uint32_t deps)
{
    for (unsigned id = 0; id < EG_MANAGER_LIMIT; ++id)
        if ((deps & EG_MANAGER_BIT(id)) && r->states[id] != EG_MANAGER_ACTIVE)
            return false;
    return true;
}

eg_boot_mode_t eg_lifecycle_boot(eg_lifecycle_t *r, bool safe_requested)
{
    if (r->busy || r->attempted || (r->events && r->events->dispatching)) return r->mode;
    r->attempted = true;
    r->busy = true;
    r->mode = safe_requested || !r->valid ? EG_BOOT_SAFE : EG_BOOT_NORMAL;
    if (!r->valid) goto done;
    /* Required managers always run before optional managers. */
    for (unsigned phase = 0; phase < 2; ++phase) {
        if (phase && r->mode == EG_BOOT_SAFE) break;
        for (unsigned n = 0; n < r->count; ++n) {
            const eg_manager_t *d = &r->managers[r->order[n]];
            const bool required = (d->flags & EG_MANAGER_REQUIRED) != 0;
            if (required != (phase == 0) || (!required && !(d->flags & EG_MANAGER_BOOT)))
                continue;
            if (!dependencies_active(r, d->dependencies)) {
                transition(r, d->id, EG_MANAGER_BLOCKED, 0);
            } else {
                int32_t error = d->init ? d->init() : 0;
                if (!error && d->start) {
                    error = d->start();
                    if (error && d->stop) {
                        const int32_t cleanup = d->stop();
                        if (cleanup) {
                            transition(r, d->id, EG_MANAGER_FAILED, error);
                            transition(r, d->id, EG_MANAGER_CLEANUP_FAILED, cleanup);
                            r->mode = EG_BOOT_SAFE;
                            stop_active(r);
                            goto done;
                        }
                    }
                }
                transition(r, d->id, error ? EG_MANAGER_FAILED : EG_MANAGER_ACTIVE, error);
            }
            if (r->states[d->id] != EG_MANAGER_ACTIVE) {
                if (required) {
                    r->mode = EG_BOOT_SAFE;
                    stop_active(r);
                    goto done;
                }
                r->mode = EG_BOOT_DEGRADED;
            }
        }
    }
done:
    if (r->events) {
        eg_events_post(r->events, (eg_event_t){EG_EVENT_BOOT_COMPLETE, EG_MANAGER_NONE, r->mode, 0});
        eg_events_dispatch(r->events, EG_EVENT_CAPACITY);
    }
    r->busy = false;
    return r->mode;
}

bool eg_lifecycle_shutdown(eg_lifecycle_t *r)
{
    if (!r->valid || r->busy || !r->attempted ||
        (r->events && r->events->dispatching)) return false;
    r->busy = true;
    bool ok = stop_active(r);
    if (!ok) r->mode = EG_BOOT_SAFE;
    r->busy = false;
    return ok;
}
