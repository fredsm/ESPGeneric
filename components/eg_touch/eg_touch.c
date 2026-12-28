#include "eg_touch.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_touch_t) <= 40, "touch context must remain compact");
#endif

static bool mutable(const eg_touch_t *m)
{
    return m && m->initialized && !m->busy && !(m->events && m->events->dispatching);
}

esp_err_t eg_touch_init(eg_touch_t *m, const eg_touch_provider_t *p,
                        eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps || (p && (!p->start || !p->stop || !p->read || !p->width || !p->height)))
        return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) ||
        !(caps->compiled&EG_CAP_TOUCH) || (caps->ready&EG_CAP_TOUCH))
        return ESP_ERR_INVALID_STATE;
    *m=(eg_touch_t){.provider=p,.caps=caps,.events=events,.initialized=true};
    return ESP_OK;
}

esp_err_t eg_touch_start(eg_touch_t *m)
{
    if (!mutable(m) || m->state!=EG_TOUCH_IDLE || (m->caps->ready&EG_CAP_TOUCH))
        return ESP_ERR_INVALID_STATE;
    if (!m->provider) return ESP_ERR_NOT_SUPPORTED;
    m->busy=true;
    m->error=m->provider->start(m->provider->context);
    if (!m->error) {
        m->state=EG_TOUCH_ACTIVE;
        (void)eg_capabilities_set_ready(m->caps,EG_CAP_TOUCH,true);
    } else {
        m->cleanup_error=m->provider->stop(m->provider->context);
        m->state=m->cleanup_error ? EG_TOUCH_FAULT : EG_TOUCH_IDLE;
    }
    m->busy=false;
    return m->error;
}

esp_err_t eg_touch_poll(eg_touch_t *m)
{
    if (!mutable(m) || m->state!=EG_TOUCH_ACTIVE) return ESP_ERR_INVALID_STATE;
    m->busy=true;
    eg_touch_sample_t sample={0};
    m->error=m->provider->read(m->provider->context,&sample);
    if (!m->error && sample.pressed &&
        (sample.x>=m->provider->width || sample.y>=m->provider->height))
        m->error=ESP_ERR_INVALID_RESPONSE;
    m->valid=!m->error;
    if (m->error) {
        m->state=EG_TOUCH_FAULT;
        (void)eg_capabilities_set_ready(m->caps,EG_CAP_TOUCH,false);
    }
    m->sample=m->valid && sample.pressed ? sample : (eg_touch_sample_t){0};
    m->busy=false;
    return m->error;
}

esp_err_t eg_touch_status(const eg_touch_t *m, eg_touch_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_touch_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    out->state=m->state; out->error=m->error; out->cleanup_error=m->cleanup_error;
    out->busy=m->busy; out->valid=m->valid;
    if (m->valid) out->sample=m->sample;
    out->available=m->provider && m->state!=EG_TOUCH_STOPPED;
    if (out->available) { out->width=m->provider->width; out->height=m->provider->height; }
    return ESP_OK;
}

esp_err_t eg_touch_stop(eg_touch_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (m->state==EG_TOUCH_IDLE || m->state==EG_TOUCH_STOPPED) return ESP_OK;
    m->busy=true;
    m->valid=false; m->sample=(eg_touch_sample_t){0};
    (void)eg_capabilities_set_ready(m->caps,EG_CAP_TOUCH,false);
    m->cleanup_error=m->provider->stop(m->provider->context);
    m->state=m->cleanup_error ? EG_TOUCH_FAULT : EG_TOUCH_IDLE;
    m->busy=false;
    return m->cleanup_error;
}

esp_err_t eg_touch_shutdown(eg_touch_t *m)
{
    if (!mutable(m) || m->state==EG_TOUCH_FAULT) return ESP_ERR_INVALID_STATE;
    esp_err_t err=eg_touch_stop(m);
    if (!err) m->state=EG_TOUCH_STOPPED;
    return err;
}
