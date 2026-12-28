#include "eg_power.h"
#include "eg_system.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_power_t) <= 32, "power policy context must remain compact");
#endif

static bool mutable(const eg_power_t *m)
{
    return m && m->initialized && m->running && !(m->events && m->events->dispatching);
}

static uint8_t profile(const eg_power_t *m)
{
    if (!m->running) return EG_POWER_NORMAL;
    if (m->performance_owners) return EG_POWER_PERFORMANCE;
    return m->power_saving ? EG_POWER_SAVING : EG_POWER_NORMAL;
}

/* A clock anomaly cannot advance idle eligibility. Requests can still be
 * revoked safely; status reports the invalid clock and denies sleep policy. */
static void mark(eg_power_t *m)
{
    uint64_t now=eg_system_uptime_us();
    if (now>=m->last_activity_us) m->last_activity_us=now;
}

static void publish(eg_power_t *m, uint8_t reason)
{
    if (m->events)
        (void)eg_events_post(m->events, (eg_event_t){EG_EVENT_POWER_POLICY,reason,
                                                   profile(m),m->power_saving});
}

esp_err_t eg_power_init(eg_power_t *m, eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps) return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) ||
        !(caps->compiled & EG_CAP_POWER) || (caps->ready & EG_CAP_POWER))
        return ESP_ERR_INVALID_STATE;
    *m=(eg_power_t){.last_activity_us=eg_system_uptime_us(),.capabilities=caps,
        .events=events,.initialized=true,.running=true};
    (void)eg_capabilities_set_ready(caps,EG_CAP_POWER,true);
    return ESP_OK;
}

esp_err_t eg_power_set_saving(eg_power_t *m, bool enabled)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (m->power_saving!=enabled) {
        m->power_saving=enabled;
        mark(m);
        publish(m,EG_POWER_EVENT_SETTING);
    }
    return ESP_OK;
}

static esp_err_t requirements(eg_power_t *m, unsigned id, unsigned flags, bool acquire)
{
    if (id>=EG_POWER_OWNER_LIMIT || !flags || (flags&~EG_POWER_REQUIRE_ALL))
        return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    uint16_t bit=(uint16_t)(1u<<id);
    uint16_t performance=m->performance_owners, no_sleep=m->no_sleep_owners;
    if (flags&EG_POWER_REQUIRE_PERFORMANCE)
        performance=acquire ? performance|bit : performance&~bit;
    if (flags&EG_POWER_REQUIRE_NO_SLEEP)
        no_sleep=acquire ? no_sleep|bit : no_sleep&~bit;
    if (performance!=m->performance_owners || no_sleep!=m->no_sleep_owners) {
        m->performance_owners=performance;
        m->no_sleep_owners=no_sleep;
        mark(m);
        publish(m,EG_POWER_EVENT_REQUIREMENTS);
    }
    return ESP_OK;
}

esp_err_t eg_power_request(eg_power_t *m, unsigned id, unsigned flags)
{
    return requirements(m,id,flags,true);
}

esp_err_t eg_power_release(eg_power_t *m, unsigned id, unsigned flags)
{
    return requirements(m,id,flags,false);
}

esp_err_t eg_power_activity(eg_power_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    uint64_t now=eg_system_uptime_us();
    if (now<m->last_activity_us) return ESP_ERR_INVALID_STATE;
    m->last_activity_us=now;
    return ESP_OK;
}

esp_err_t eg_power_status(const eg_power_t *m, eg_power_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_power_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    uint64_t now=eg_system_uptime_us();
    bool clock_valid=now>=m->last_activity_us;
    uint8_t effective=profile(m);
    *out=(eg_power_status_t){.last_activity_us=m->last_activity_us,
        .idle_us=clock_valid ? now-m->last_activity_us : 0,
        .performance_owners=m->performance_owners,.no_sleep_owners=m->no_sleep_owners,
        .profile=effective,.power_saving=m->power_saving,.running=m->running,
        .clock_valid=clock_valid,.policy_allows_light_sleep=
            m->running && clock_valid && effective==EG_POWER_SAVING && !m->no_sleep_owners};
    return ESP_OK;
}

esp_err_t eg_power_shutdown(eg_power_t *m)
{
    if (!m || !m->initialized || (m->events && m->events->dispatching))
        return ESP_ERR_INVALID_STATE;
    if (!m->running) return ESP_OK;
    if (m->performance_owners || m->no_sleep_owners) return ESP_ERR_INVALID_STATE;
    m->running=false;
    (void)eg_capabilities_set_ready(m->capabilities,EG_CAP_POWER,false);
    publish(m,EG_POWER_EVENT_STOP);
    return ESP_OK;
}
