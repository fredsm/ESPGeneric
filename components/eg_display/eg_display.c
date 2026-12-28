#include "eg_display.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_display_t) <= 32, "display context must remain compact");
#endif

static bool mutable(const eg_display_t *m)
{
    return m && m->initialized && !m->busy && !(m->events && m->events->dispatching);
}

esp_err_t eg_display_init(eg_display_t *m, const eg_display_provider_t *p,
                          eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps || (p && (!p->start || !p->stop || !p->write ||
        !p->info.width || !p->info.height || p->info.format<EG_DISPLAY_RGB565 ||
        p->info.format>EG_DISPLAY_MONO1))) return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) ||
        !(caps->compiled&EG_CAP_DISPLAY) || (caps->ready&EG_CAP_DISPLAY))
        return ESP_ERR_INVALID_STATE;
    *m=(eg_display_t){.provider=p,.caps=caps,.events=events,.initialized=true};
    return ESP_OK;
}

esp_err_t eg_display_start(eg_display_t *m)
{
    if (!mutable(m) || m->state!=EG_DISPLAY_IDLE || (m->caps->ready&EG_CAP_DISPLAY))
        return ESP_ERR_INVALID_STATE;
    if (!m->provider) return ESP_ERR_NOT_SUPPORTED;
    m->busy=true;
    m->error=m->provider->start(m->provider->context);
    if (!m->error) {
        m->state=EG_DISPLAY_ACTIVE;
        (void)eg_capabilities_set_ready(m->caps,EG_CAP_DISPLAY,true);
    } else {
        m->cleanup_error=m->provider->stop(m->provider->context);
        m->state=m->cleanup_error ? EG_DISPLAY_FAULT : EG_DISPLAY_IDLE;
    }
    m->busy=false;
    return m->error;
}

esp_err_t eg_display_write(eg_display_t *m, const eg_display_region_t *r,
                           const void *pixels, size_t bytes)
{
    if (!mutable(m) || m->state!=EG_DISPLAY_ACTIVE) return ESP_ERR_INVALID_STATE;
    if (!r || !pixels || !r->width || !r->height) return ESP_ERR_INVALID_ARG;
    const eg_display_info_t *i=&m->provider->info;
    /* Subtraction/size division avoids wrap at 16-bit geometry and size_t. */
    if (r->x>=i->width || r->y>=i->height ||
        r->width>i->width-r->x || r->height>i->height-r->y) return ESP_ERR_INVALID_ARG;
    size_t row=i->format==EG_DISPLAY_MONO1 ? ((size_t)r->width+7u)/8u :
        (size_t)r->width*(i->format==EG_DISPLAY_RGB565 ? 2u : 3u);
    if (row>SIZE_MAX/r->height || bytes!=row*r->height) return ESP_ERR_INVALID_SIZE;
    m->busy=true;
    m->error=m->provider->write(m->provider->context,r,pixels,bytes);
    if (m->error) {
        m->state=EG_DISPLAY_FAULT;
        (void)eg_capabilities_set_ready(m->caps,EG_CAP_DISPLAY,false);
    }
    m->busy=false;
    return m->error;
}

esp_err_t eg_display_stop(eg_display_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (m->state==EG_DISPLAY_IDLE || m->state==EG_DISPLAY_STOPPED) return ESP_OK;
    m->busy=true;
    (void)eg_capabilities_set_ready(m->caps,EG_CAP_DISPLAY,false);
    m->cleanup_error=m->provider->stop(m->provider->context);
    m->state=m->cleanup_error ? EG_DISPLAY_FAULT : EG_DISPLAY_IDLE;
    m->busy=false;
    return m->cleanup_error;
}

esp_err_t eg_display_status(const eg_display_t *m, eg_display_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_display_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    out->state=m->state; out->error=m->error; out->cleanup_error=m->cleanup_error;
    out->busy=m->busy;
    out->available=m->provider && m->state!=EG_DISPLAY_STOPPED;
    if (out->available) out->info=m->provider->info;
    return ESP_OK;
}

esp_err_t eg_display_shutdown(eg_display_t *m)
{
    if (!mutable(m) || m->state==EG_DISPLAY_FAULT) return ESP_ERR_INVALID_STATE;
    esp_err_t err=eg_display_stop(m);
    if (!err) m->state=EG_DISPLAY_STOPPED;
    return err;
}
