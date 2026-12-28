#include "eg_presentation.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_presentation_t)<=40, "presentation context budget");
#endif
static bool mutable(const eg_presentation_t *m)
{
    return m && m->initialized && m->state!=EG_PRESENTATION_STOPPED && !m->busy &&
        !(m->power->events && m->power->events->dispatching);
}
static bool peers_idle(const eg_presentation_t *m)
{
    return m->display->initialized && !m->display->busy && m->display->state==EG_DISPLAY_IDLE &&
        (!m->touch || (m->touch->initialized && !m->touch->busy && m->touch->state==EG_TOUCH_IDLE));
}
bool eg_presentation_sleep_quiescent(const eg_presentation_t *m)
{
    return m && m->initialized && !m->busy && !m->held && !m->lamp_open &&
        m->state==EG_PRESENTATION_IDLE && peers_idle(m);
}
esp_err_t eg_presentation_init(eg_presentation_t *m, eg_display_t *d, eg_touch_t *t,
    eg_power_t *p, unsigned owner, const eg_backlight_provider_t *lamp, eg_presentation_config_t settings)
{
    if (!m || !d || !p || owner>=EG_POWER_OWNER_LIMIT || !eg_presentation_config_valid(settings) ||
        (lamp && (!lamp->start || !lamp->set || !lamp->stop))) return ESP_ERR_INVALID_ARG;
    if (m->initialized || !d->initialized || (t && !t->initialized) || !p->running ||
        (p->events && p->events->dispatching) ||
        (p->no_sleep_owners&(1u<<owner)) || (p->performance_owners&(1u<<owner)))
        return ESP_ERR_INVALID_STATE;
    *m=(eg_presentation_t){.display=d,.touch=t,.power=p,.lamp=lamp,.owner=(uint8_t)owner,
        .settings=settings,.initialized=true};
    if (!peers_idle(m)) { *m=(eg_presentation_t){0}; return ESP_ERR_INVALID_STATE; }
    return ESP_OK;
}
/* Stop in reverse order, even if an earlier step failed. Do not release
 * the hold until all resources are known stopped. First error wins. */
static esp_err_t close_session(eg_presentation_t *m)
{
    esp_err_t e=ESP_OK, next;
    if (m->lamp_open) {
        e=m->lamp->stop(m->lamp->context);
        if (!e) { m->lamp_open=false; m->applied=0; }
    }
    if (m->touch) { next=eg_touch_stop(m->touch); if (!e) e=next; }
    next=eg_display_stop(m->display); if (!e) e=next;
    if (!e && !peers_idle(m)) e=ESP_ERR_INVALID_STATE;
    if (!e && m->held) {
        e=eg_power_release(m->power,m->owner,EG_POWER_REQUIRE_NO_SLEEP);
        if (!e) m->held=false;
    }
    m->cleanup_error=e;
    m->state=e ? EG_PRESENTATION_FAULT : EG_PRESENTATION_IDLE;
    return e;
}
esp_err_t eg_presentation_resume(eg_presentation_t *m)
{
    if (!mutable(m) || !eg_presentation_sleep_quiescent(m)) return ESP_ERR_INVALID_STATE;
    if (!m->display->provider) return ESP_ERR_NOT_SUPPORTED;
    m->busy=true; m->error=eg_power_request(m->power,m->owner,EG_POWER_REQUIRE_NO_SLEEP);
    if (!m->error) {
        m->held=true;
        /* Establish OFF before enabling panel, to avoid a visible uninitialized frame. */
        if (m->lamp) { m->lamp_open=true; m->error=m->lamp->start(m->lamp->context); }
        if (!m->error) m->error=eg_display_start(m->display);
        if (!m->error && m->touch && m->touch->provider) m->error=eg_touch_start(m->touch);
        if (m->error) {
            /* Managers already unwind their own failed startup. A retained
             * fault is not implicitly retried; explicit suspend is required. */
            if (m->display->state==EG_DISPLAY_FAULT || (m->touch && m->touch->state==EG_TOUCH_FAULT)) {
                m->state=EG_PRESENTATION_FAULT;
                m->cleanup_error=m->display->cleanup_error ? m->display->cleanup_error : (m->touch ? m->touch->cleanup_error : ESP_ERR_INVALID_STATE);
            } else (void)close_session(m);
        } else { m->state=EG_PRESENTATION_DARK; m->cleanup_error=ESP_OK; }
    }
    m->busy=false;
    return m->error;
}
esp_err_t eg_presentation_reveal(eg_presentation_t *m)
{
    if (!mutable(m) || (m->state!=EG_PRESENTATION_DARK && m->state!=EG_PRESENTATION_VISIBLE) ||
        m->display->state!=EG_DISPLAY_ACTIVE || (m->touch && m->touch->provider &&
        m->touch->state!=EG_TOUCH_ACTIVE)) return ESP_ERR_INVALID_STATE;
    m->busy=true;
    m->error=m->lamp ? m->lamp->set(m->lamp->context,m->settings.brightness) : ESP_OK;
    if (m->error) m->state=EG_PRESENTATION_FAULT;
    else {
        m->applied=m->lamp ? m->settings.brightness : 0; m->state=EG_PRESENTATION_VISIBLE;
        (void)eg_power_activity(m->power);
    }
    m->busy=false;
    return m->error;
}
esp_err_t eg_presentation_configure(eg_presentation_t *m, eg_presentation_config_t settings)
{
    if (!eg_presentation_config_valid(settings)) return ESP_ERR_INVALID_ARG;
    if (!mutable(m) || m->state==EG_PRESENTATION_FAULT) return ESP_ERR_INVALID_STATE;
    eg_presentation_config_t previous=m->settings;
    m->settings=settings;
    if (m->state==EG_PRESENTATION_VISIBLE && settings.brightness!=previous.brightness) {
        esp_err_t e=eg_presentation_reveal(m);
        if (e) { m->settings=previous; return e; }
    }
    return ESP_OK;
}
esp_err_t eg_presentation_suspend(eg_presentation_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (eg_presentation_sleep_quiescent(m)) return ESP_OK;
    /* Refuse implicit adoption of a directly started peer. */
    if (!m->held) return ESP_ERR_INVALID_STATE;
    m->busy=true;
    esp_err_t e=close_session(m);
    m->busy=false;
    return e;
}
esp_err_t eg_presentation_idle_step(eg_presentation_t *m, bool work_drained)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!work_drained || m->state!=EG_PRESENTATION_VISIBLE || !m->settings.timeout_seconds ||
        (m->touch && m->touch->provider && (!m->touch->valid || m->touch->sample.pressed))) return ESP_OK;
    eg_power_status_t s;
    esp_err_t e=eg_power_status(m->power,&s);
    if (e) return e;
    if (!s.running || !s.clock_valid || s.profile!=EG_POWER_SAVING ||
        (s.no_sleep_owners&~(1u<<m->owner)) ||
        s.idle_us<(uint64_t)m->settings.timeout_seconds*1000000u) return ESP_OK;
    return eg_presentation_suspend(m);
}
esp_err_t eg_presentation_status(const eg_presentation_t *m, eg_presentation_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_presentation_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    *out=(eg_presentation_status_t){.settings=m->settings,.error=m->error,.cleanup_error=m->cleanup_error,
        .state=m->state,.applied=m->applied,.backlight_available=m->lamp!=NULL,
        .sleep_blocked=!eg_presentation_sleep_quiescent(m),.redraw_required=m->state==EG_PRESENTATION_DARK};
    return ESP_OK;
}
esp_err_t eg_presentation_shutdown(eg_presentation_t *m)
{
    if (!mutable(m) || m->state==EG_PRESENTATION_FAULT) return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_presentation_suspend(m);
    if (!e) m->state=EG_PRESENTATION_STOPPED;
    return e;
}
