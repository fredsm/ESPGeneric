#include "eg_battery.h"
#include <stddef.h>
#include "eg_system.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_battery_t) <= 48, "battery context must remain compact");
#endif

static bool mutable(const eg_battery_t *m)
{
    return m && m->initialized && m->running && !m->busy &&
        !(m->events && m->events->dispatching);
}

static bool valid_sample(const eg_battery_sample_t *s)
{
    return s->source<=EG_SOURCE_EXTERNAL && s->presence<=EG_BATTERY_PRESENT &&
        s->charge<=EG_CHARGE_FULL &&
        (s->presence!=EG_BATTERY_ABSENT || (!s->millivolts && s->charge==EG_CHARGE_UNKNOWN &&
                                           s->source!=EG_SOURCE_BATTERY)) &&
        (s->source!=EG_SOURCE_BATTERY || s->charge!=EG_CHARGE_CHARGING);
}

esp_err_t eg_battery_init(eg_battery_t *m, const eg_battery_provider_t *p,
                         eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps || (p && (!p->read || !p->cleanup ||
        ((p->low_mv || p->critical_mv) && (!p->critical_mv || p->critical_mv>=p->low_mv)))))
        return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) || !(caps->compiled&EG_CAP_BATTERY) || (caps->ready&EG_CAP_BATTERY))
        return ESP_ERR_INVALID_STATE;
    *m=(eg_battery_t){.provider=p,.caps=caps,.events=events,.initialized=true,.running=true,
                      .error=p ? ESP_OK : ESP_ERR_NOT_SUPPORTED};
    return ESP_OK;
}

static void invalidate(eg_battery_t *m)
{
    m->valid=false;
    m->sample=(eg_battery_sample_t){0};
    m->sampled_us=0;
    (void)eg_capabilities_set_ready(m->caps,EG_CAP_BATTERY,false);
}

esp_err_t eg_battery_refresh(eg_battery_t *m)
{
    if (!mutable(m) || m->cleanup_pending) return ESP_ERR_INVALID_STATE;
    if (!m->provider) return ESP_ERR_NOT_SUPPORTED;
    m->busy=true;
    invalidate(m);
    eg_battery_sample_t sample={0};
    uint64_t before=eg_system_uptime_us();
    esp_err_t err=m->provider->read(m->provider->context,&sample);
    if (!err && (!valid_sample(&sample) ||
        (!sample.millivolts && !sample.source && !sample.presence && !sample.charge)))
        err=ESP_ERR_INVALID_STATE;
    m->cleanup_error=m->provider->cleanup(m->provider->context);
    m->cleanup_pending=m->cleanup_error!=ESP_OK;
    uint64_t after=eg_system_uptime_us();
    if (!err && after<before) err=ESP_ERR_INVALID_STATE;
    m->error=err;
    if (!err && !m->cleanup_pending) {
        m->sample=sample;
        m->sampled_us=after;
        m->valid=true;
        (void)eg_capabilities_set_ready(m->caps,EG_CAP_BATTERY,true);
    }
    m->busy=false;
    return err ? err : m->cleanup_error;
}

esp_err_t eg_battery_status(const eg_battery_t *m, eg_battery_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_battery_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    out->available=m->running && m->provider!=NULL;
    out->error=m->error;
    out->cleanup_error=m->cleanup_error;
    out->cleanup_pending=m->cleanup_pending;
    uint64_t now=eg_system_uptime_us();
    if (!m->running || !m->valid || now<m->sampled_us) return ESP_OK;
    out->valid=true;
    out->sample=m->sample;
    out->sampled_us=m->sampled_us;
    out->age_us=now-m->sampled_us;
    uint16_t mv=m->sample.millivolts;
    if (mv && m->provider->low_mv)
        out->level=mv<=m->provider->critical_mv ? EG_BATTERY_CRITICAL :
                   mv<=m->provider->low_mv ? EG_BATTERY_LOW : EG_BATTERY_NORMAL;
    return ESP_OK;
}

esp_err_t eg_battery_cleanup(eg_battery_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!m->cleanup_pending) return ESP_OK;
    m->busy=true;
    m->cleanup_error=m->provider->cleanup(m->provider->context);
    m->cleanup_pending=m->cleanup_error!=ESP_OK;
    m->busy=false;
    return m->cleanup_error;
}

bool eg_battery_sleep_quiescent(const eg_battery_t *m)
{
    return mutable(m) && !m->cleanup_pending;
}

esp_err_t eg_battery_shutdown(eg_battery_t *m)
{
    if (!m || !m->initialized || m->busy || (m->events && m->events->dispatching))
        return ESP_ERR_INVALID_STATE;
    if (!m->running) return ESP_OK;
    if (m->cleanup_pending) return ESP_ERR_INVALID_STATE;
    invalidate(m);
    m->running=false;
    return ESP_OK;
}
