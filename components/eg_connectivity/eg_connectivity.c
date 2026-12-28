#include "eg_connectivity.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_connectivity_t) <= 120, "connection registry must remain bounded");
#endif

uint8_t eg_conn_native_board_mask(uint32_t board_caps)
{
    uint8_t result = 0;
    if (board_caps & EG_CAP_WIFI) result |= EG_CONN_BIT(EG_CONN_STA) | EG_CONN_BIT(EG_CONN_AP);
    if (board_caps & EG_CAP_BLE) result |= EG_CONN_BIT(EG_CONN_BLE);
    /* MAC/USB silicon presence is not a verified Ethernet/USB binding. */
    return result;
}

eg_conn_policy_t eg_conn_default_policy(void)
{
    eg_conn_policy_t p = {0};
    for (unsigned k = 0; k < EG_CONN_KIND_COUNT; ++k) {
        p.coexist[k] = EG_CONN_MASK & ~EG_CONN_BIT(k);
        p.priority[k] = (uint8_t)k;
    }
    return p;
}

static bool policy_valid(const eg_conn_policy_t *p)
{
    uint8_t priorities = 0;
    for (unsigned k = 0; k < EG_CONN_KIND_COUNT; ++k) {
        if ((p->coexist[k] & ~(EG_CONN_MASK & ~EG_CONN_BIT(k))) ||
            p->priority[k] >= EG_CONN_KIND_COUNT ||
            (priorities & EG_CONN_BIT(p->priority[k]))) return false;
        priorities |= EG_CONN_BIT(p->priority[k]);
        for (unsigned j = 0; j < EG_CONN_KIND_COUNT; ++j)
            if (!!(p->coexist[k] & EG_CONN_BIT(j)) !=
                !!(p->coexist[j] & EG_CONN_BIT(k))) return false;
    }
    return true;
}

static const eg_conn_provider_t *provider(const eg_connectivity_t *m, unsigned kind)
{
    for (unsigned i = 0; i < m->count; ++i)
        if (m->providers[i].kind == kind) return &m->providers[i];
    return NULL;
}

static bool mutable(const eg_connectivity_t *m)
{
    return m && m->initialized && m->running && !m->busy &&
           !(m->events && m->events->dispatching);
}

static bool eligible(const eg_connectivity_t *m, unsigned k)
{
    return (m->board & m->compiled & EG_CONN_BIT(k)) != 0;
}

/* Hold busy across pure admission callbacks as well as native callbacks. */
static bool admit(const eg_connectivity_t *m, const eg_conn_policy_t *policy, uint8_t proposed)
{
    for (unsigned k = 0; k < EG_CONN_KIND_COUNT; ++k) {
        const uint8_t bit = EG_CONN_BIT(k);
        if (!(proposed & bit)) continue;
        const eg_conn_provider_t *p = provider(m, k);
        if (!p || (proposed & ~(bit | (policy->coexist[k] & p->coexist))) ||
            (p->ops->admit && !p->ops->admit(p->context, proposed))) return false;
    }
    return true;
}

static void ready(eg_connectivity_t *m, unsigned k, bool value)
{
    if (value) m->ready |= EG_CONN_BIT(k);
    else m->ready &= ~EG_CONN_BIT(k);
    (void)eg_capabilities_set_ready(m->capabilities, EG_CAP_CONNECTIVITY, m->ready != 0);
}

static void publish(eg_connectivity_t *m, unsigned k)
{
    const eg_conn_status_t *s = &m->slots[k];
    if (m->events)
        (void)eg_events_post(m->events, (eg_event_t){EG_EVENT_CONNECTION_STATE,
            (uint8_t)k, s->state, s->state == EG_CONN_QUARANTINED ? s->cleanup_error : s->error});
}

esp_err_t eg_conn_init(eg_connectivity_t *m, const eg_conn_provider_t *p, size_t count,
                       uint8_t board, eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps || count > EG_CONN_PROVIDER_LIMIT || (count && !p) ||
        (board & ~EG_CONN_MASK)) return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) ||
        !(caps->compiled & EG_CAP_CONNECTIVITY) || (caps->ready & EG_CAP_CONNECTIVITY))
        return ESP_ERR_INVALID_STATE;
    uint8_t compiled = 0;
    for (size_t i = 0; i < count; ++i) {
        const eg_conn_provider_t *d = &p[i];
        if (d->kind >= EG_CONN_KIND_COUNT || !d->ops || !d->ops->start || !d->ops->stop ||
            (d->coexist & ~(EG_CONN_MASK & ~EG_CONN_BIT(d->kind))) ||
            (compiled & EG_CONN_BIT(d->kind))) return ESP_ERR_INVALID_ARG;
        /* Shared native radio contexts are allowed; adapters must coordinate
         * shared native state and resource claims across the logical modes. */
        compiled |= EG_CONN_BIT(d->kind);
    }
    *m = (eg_connectivity_t){.providers=p, .capabilities=caps, .events=events,
        .policy=eg_conn_default_policy(), .board=board, .compiled=compiled,
        .count=(uint8_t)count, .initialized=true, .running=true};
    return ESP_OK;
}

esp_err_t eg_conn_status(const eg_connectivity_t *m, unsigned k, eg_conn_status_t *out)
{
    if (!out || k >= EG_CONN_KIND_COUNT) return ESP_ERR_INVALID_ARG;
    *out = (eg_conn_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    if (!(m->compiled & EG_CONN_BIT(k))) return ESP_ERR_NOT_FOUND;
    *out = m->slots[k];
    return ESP_OK;
}

esp_err_t eg_conn_diagnostic(const eg_connectivity_t *m, unsigned k, eg_conn_diag_t *out)
{
    if (!out || k >= EG_CONN_KIND_COUNT) return ESP_ERR_INVALID_ARG;
    *out = (eg_conn_diag_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    const uint8_t bit = EG_CONN_BIT(k);
    const eg_conn_provider_t *p = provider(m,k);
    *out = (eg_conn_diag_t){.status=m->slots[k], .policy=m->policy.coexist[k],
        .priority=m->policy.priority[k], .hardware=p?p->coexist:0,
        .board=!!(m->board&bit), .compiled=!!(m->compiled&bit),
        .occupied=!!(m->occupied&bit), .ready=!!(m->ready&bit), .running=m->running};
    if (eligible(m,k) && p) {
        for (unsigned j=0;j<EG_CONN_KIND_COUNT;++j) {
            const eg_conn_provider_t *peer=provider(m,j);
            if (eligible(m,j) && peer && (peer->coexist&bit) &&
                (out->policy&out->hardware&EG_CONN_BIT(j))) out->pairwise|=EG_CONN_BIT(j);
        }
    }
    return ESP_OK;
}

esp_err_t eg_conn_set_policy(eg_connectivity_t *m, const eg_conn_policy_t *p)
{
    if (!p || !policy_valid(p)) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    m->busy = true;
    const bool ok = admit(m, p, m->occupied);
    if (ok) m->policy = *p;
    m->busy = false;
    return ok ? ESP_OK : ESP_ERR_INVALID_STATE;
}

/* Cleanup while busy. Never clear occupied on uncertain native cleanup. */
static esp_err_t stop(eg_connectivity_t *m, unsigned k, esp_err_t operation_error)
{
    eg_conn_status_t *s = &m->slots[k];
    ready(m, k, false);
    s->state = EG_CONN_STOPPING;
    const eg_conn_provider_t *p = provider(m, k);
    s->cleanup_error = p->ops->stop(p->context);
    s->error = operation_error;
    if (s->cleanup_error) {
        s->state = EG_CONN_QUARANTINED;
    } else {
        m->occupied &= ~EG_CONN_BIT(k);
        s->state = operation_error ? EG_CONN_FAILED : EG_CONN_IDLE;
    }
    publish(m, k);
    return operation_error ? operation_error : s->cleanup_error;
}

/* No automatic eviction, queue, retry or timeout engine. Start admission
 * checks all occupied connections including quarantined ones. */
static esp_err_t start(eg_connectivity_t *m, unsigned k)
{
    eg_conn_status_t *s = &m->slots[k];
    const uint8_t bit = EG_CONN_BIT(k);
    if (s->state == EG_CONN_QUARANTINED) return ESP_ERR_INVALID_STATE;
    if (m->occupied & bit) return ESP_OK;
    if (m->sequence == UINT32_MAX || !admit(m, &m->policy, m->occupied | bit))
        return ESP_ERR_INVALID_STATE;
    s->generation = ++m->sequence;
    s->state = EG_CONN_STARTING;
    s->error = s->cleanup_error = ESP_OK;
    m->occupied |= bit;
    const eg_conn_provider_t *p = provider(m, k);
    const esp_err_t err = p->ops->start(p->context, s->generation);
    if (err) return stop(m, k, err);
    publish(m, k);
    return ESP_OK;
}

esp_err_t eg_conn_set_mode(eg_connectivity_t *m, unsigned k, eg_conn_mode_t mode)
{
    if (k >= EG_CONN_KIND_COUNT || (unsigned)mode > EG_CONN_ON) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!eligible(m, k)) return ESP_ERR_NOT_SUPPORTED;
    eg_conn_status_t *s = &m->slots[k];
    if (s->state == EG_CONN_QUARANTINED || (mode == EG_CONN_OFF && s->owners))
        return ESP_ERR_INVALID_STATE;
    m->busy = true;
    esp_err_t err = ESP_OK;
    if (mode == EG_CONN_ON) {
        err = start(m, k);
        if (!err) s->mode = mode;
    } else {
        /* AUTO releases the system hold; OFF cannot evict client owners. */
        s->mode = mode;
        if (!s->owners && (m->occupied & EG_CONN_BIT(k))) err = stop(m, k, ESP_OK);
    }
    m->busy = false;
    return err;
}

esp_err_t eg_conn_request(eg_connectivity_t *m, unsigned k, unsigned owner)
{
    if (k >= EG_CONN_KIND_COUNT || owner >= EG_CONN_OWNER_LIMIT) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!eligible(m, k)) return ESP_ERR_NOT_SUPPORTED;
    eg_conn_status_t *s = &m->slots[k];
    if (s->mode == EG_CONN_OFF) return ESP_ERR_INVALID_STATE;
    m->busy = true;
    const esp_err_t err = start(m, k);
    if (!err) s->owners |= (uint16_t)(1u << owner);
    m->busy = false;
    return err;
}

esp_err_t eg_conn_release(eg_connectivity_t *m, unsigned k, unsigned owner)
{
    if (k >= EG_CONN_KIND_COUNT || owner >= EG_CONN_OWNER_LIMIT) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!eligible(m, k)) return ESP_ERR_NOT_SUPPORTED;
    eg_conn_status_t *s = &m->slots[k];
    const uint16_t bit = (uint16_t)(1u << owner);
    if (!(s->owners & bit)) return ESP_OK;
    m->busy = true;
    s->owners &= ~bit;
    esp_err_t err = ESP_OK;
    if (m->occupied & EG_CONN_BIT(k)) {
        if (s->state == EG_CONN_QUARANTINED) err=s->cleanup_error;
        else if (!s->owners && s->mode != EG_CONN_ON) err=stop(m,k,ESP_OK);
        else {
            const eg_conn_provider_t *p=provider(m,k);
            if (p->ops->release && (err=p->ops->release(p->context,owner)))
                err=stop(m,k,err);
        }
    }
    m->busy = false;
    return err;
}

esp_err_t eg_conn_report(eg_connectivity_t *m, unsigned k, uint32_t generation,
                         eg_conn_state_t state, esp_err_t error)
{
    if (k >= EG_CONN_KIND_COUNT || !generation ||
        (state != EG_CONN_CONNECTING && state != EG_CONN_LINK_UP &&
         state != EG_CONN_READY && state != EG_CONN_FAILED) ||
        ((state == EG_CONN_FAILED) != (error != ESP_OK))) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    eg_conn_status_t *s = &m->slots[k];
    if (!(m->occupied & EG_CONN_BIT(k)) || s->generation != generation ||
        s->state == EG_CONN_QUARANTINED) return ESP_ERR_INVALID_STATE;
    m->busy = true;
    esp_err_t err = ESP_OK;
    if (state == EG_CONN_FAILED) err = stop(m, k, error);
    else if (s->state != state) {
        s->state = state;
        ready(m, k, state == EG_CONN_READY);
        publish(m, k);
    }
    m->busy = false;
    return err;
}

esp_err_t eg_conn_shutdown(eg_connectivity_t *m)
{
    if (!m || !m->initialized || m->busy || (m->events && m->events->dispatching))
        return ESP_ERR_INVALID_STATE;
    m->running = false;
    m->busy = true;
    /* Reverse start order without a second order array. Quarantine survives
     * repeated shutdown; unrelated providers still stop. */
    uint8_t pending = m->occupied;
    while (pending) {
        unsigned newest = EG_CONN_KIND_COUNT;
        for (unsigned k = 0; k < EG_CONN_KIND_COUNT; ++k)
            if ((pending & EG_CONN_BIT(k)) &&
                (newest == EG_CONN_KIND_COUNT || m->slots[k].generation > m->slots[newest].generation))
                newest = k;
        pending &= ~EG_CONN_BIT(newest);
        if (m->slots[newest].state != EG_CONN_QUARANTINED) (void)stop(m, newest, ESP_OK);
    }
    esp_err_t err = ESP_OK;
    for (unsigned k = 0; k < EG_CONN_KIND_COUNT; ++k) {
        m->slots[k].mode = EG_CONN_OFF;
        m->slots[k].owners = 0;
        if (m->slots[k].state == EG_CONN_QUARANTINED && !err) err = m->slots[k].cleanup_error;
    }
    m->busy = false;
    return err;
}

bool eg_conn_sleep_quiescent(const eg_connectivity_t *m)
{
    if (!m || !m->initialized || !m->running || m->busy || m->occupied || m->ready)
        return false;
    for (unsigned i=0;i<EG_CONN_KIND_COUNT;++i) {
        if (!(m->compiled & EG_CONN_BIT(i))) continue;
        const eg_conn_status_t *s=&m->slots[i];
        if (s->owners || s->mode==EG_CONN_ON || s->cleanup_error ||
            (s->state!=EG_CONN_IDLE && s->state!=EG_CONN_FAILED)) return false;
    }
    return true;
}
