#include "eg_storage_private.h"

_Static_assert(EG_STORAGE_VOLUME_LIMIT == 2, "Stage 2 foundation volume limit");
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_storage_t) <= 96, "storage registry must remain compact");
#endif

#ifdef EG_INSPECTOR
eg_storage_watch_t *eg_storage_watch;
#endif
size_t eg_storage_find(const eg_storage_t *s, uint8_t id)
{
    if (s && s->initialized)
        for (size_t i = 0; i < s->count; ++i)
            if (s->providers[i].id == id) return i;
    return EG_STORAGE_VOLUME_LIMIT;
}

static void publish_ready(eg_storage_t *s)
{
    /* Eligibility was established at init; no other owner changes this bit. */
    (void)eg_capabilities_set_ready(s->capabilities, EG_CAP_STORAGE, s->mounted != 0);
}

esp_err_t eg_storage_init(eg_storage_t *s, const eg_storage_provider_t *p,
                          size_t count, eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!s || !caps || count > EG_STORAGE_VOLUME_LIMIT || (count && !p))
        return ESP_ERR_INVALID_ARG;
    if (s->initialized || (events && events->dispatching) ||
        !(caps->compiled & EG_CAP_STORAGE) || (caps->ready & EG_CAP_STORAGE))
        return ESP_ERR_INVALID_STATE;
    for (size_t i = 0; i < count; ++i) {
        const eg_storage_provider_t *d = &p[i];
        if (d->id == EG_STORAGE_NO_VOLUME || d->kind < EG_STORAGE_FLASH ||
            d->kind > EG_STORAGE_SDMMC || !(d->capabilities & EG_STORAGE_READ) ||
            (d->capabilities & ~(EG_STORAGE_READ | EG_STORAGE_WRITE | EG_STORAGE_REMOVABLE)) ||
            !d->ops || !d->ops->mount || !d->ops->unmount || !eg_fs_provider_valid(d) ||
            (d->format && !(d->capabilities & EG_STORAGE_WRITE)))
            return ESP_ERR_INVALID_ARG;
        for (size_t j = 0; j < i; ++j)
            if (p[j].id == d->id || (d->context && p[j].context == d->context)) return ESP_ERR_INVALID_ARG;
    }
    *s = (eg_storage_t){.providers=p, .capabilities=caps, .events=events, .count=(uint8_t)count,
                        .initialized=true, .running=true};
    for (size_t i = 0; i < count; ++i) s->volumes[i].state = EG_VOLUME_UNMOUNTED;
    return ESP_OK;
}

const eg_volume_status_t *eg_storage_status(const eg_storage_t *s, uint8_t id)
{
    const size_t i = eg_storage_find(s, id);
    return i < EG_STORAGE_VOLUME_LIMIT ? &s->volumes[i] : NULL;
}

esp_err_t eg_storage_volume_info(const eg_storage_t *s, size_t index,
                                eg_storage_volume_info_t *info)
{
    if (!info) return ESP_ERR_INVALID_ARG;
    *info = (eg_storage_volume_info_t){0};
    if (!s) return ESP_ERR_INVALID_ARG;
    if (!s->initialized) return ESP_ERR_INVALID_STATE;
    if (index >= s->count) return ESP_ERR_NOT_FOUND;
    const eg_storage_provider_t *p = &s->providers[index];
    *info = (eg_storage_volume_info_t){.status=s->volumes[index], .id=p->id,
        .kind=p->kind, .capabilities=p->capabilities};
    for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n)
        if (s->handles[n].token && s->handles[n].volume == index) ++info->handles;
    return ESP_OK;
}

static void publish_volume(eg_storage_t *s, size_t i)
{
    if (!s->events) return;
    const eg_volume_status_t *v = &s->volumes[i];
    (void)eg_events_post(s->events, (eg_event_t){EG_EVENT_STORAGE_VOLUME,
        s->providers[i].id, v->state,
        v->state == EG_VOLUME_QUARANTINED ? v->cleanup_error : v->error});
}

/* Called only within the busy guard, after successful mount or an attempted
 * mount that failed. Unknown cleanup is permanent for this manager session. */
static esp_err_t cleanup(eg_storage_t *s, size_t i)
{
    eg_volume_status_t *v = &s->volumes[i];
    const eg_storage_provider_t *p = &s->providers[i];
    v->state = EG_VOLUME_UNMOUNTING;
    v->writable = false;
    const esp_err_t err = p->ops->unmount(p->context);
    v->cleanup_error = err;
    v->state = err == ESP_OK ? EG_VOLUME_UNMOUNTED : EG_VOLUME_QUARANTINED;
    return err;
}

esp_err_t eg_storage_mount(eg_storage_t *s, uint8_t id, bool writable)
{
    if (!s) return ESP_ERR_INVALID_ARG;
    if (!eg_storage_can_mutate(s)) return ESP_ERR_INVALID_STATE;
    const size_t i = eg_storage_find(s, id);
    if (i == EG_STORAGE_VOLUME_LIMIT) return ESP_ERR_NOT_FOUND;
    eg_volume_status_t *v = &s->volumes[i];
    const eg_storage_provider_t *p = &s->providers[i];
    if (v->state != EG_VOLUME_UNMOUNTED) return ESP_ERR_INVALID_STATE;
    if (writable && !(p->capabilities & EG_STORAGE_WRITE)) return ESP_ERR_NOT_SUPPORTED;
    s->busy = true;
    *v = (eg_volume_status_t){.state=EG_VOLUME_MOUNTING};
    v->error = p->ops->mount(p->context, writable);
    if (v->error == ESP_OK) {
#ifdef EG_INSPECTOR
        if(eg_storage_watch && eg_storage_watch->service==s)eg_storage_watch->generation[i]++;
#endif
        v->state = EG_VOLUME_MOUNTED;
        v->writable = writable;
        s->order[s->mounted++] = (uint8_t)i;
        publish_ready(s);
    } else {
        (void)cleanup(s, i);
    }
    publish_volume(s, i);
    s->busy = false;
    return v->error;
}

esp_err_t eg_storage_format(eg_storage_t *s, uint8_t id, bool confirmed)
{
    if (!s || !confirmed) return ESP_ERR_INVALID_ARG;
    if (!eg_storage_can_mutate(s)) return ESP_ERR_INVALID_STATE;
    const size_t i = eg_storage_find(s, id);
    if (i == EG_STORAGE_VOLUME_LIMIT) return ESP_ERR_NOT_FOUND;
    eg_volume_status_t *v = &s->volumes[i];
    const eg_storage_provider_t *p = &s->providers[i];
    if (v->state != EG_VOLUME_UNMOUNTED) return ESP_ERR_INVALID_STATE;
    if (!(p->capabilities & EG_STORAGE_WRITE) || !p->format) return ESP_ERR_NOT_SUPPORTED;
    s->busy = true;
    *v = (eg_volume_status_t){.state=EG_VOLUME_FORMATTING};
    v->error = p->format(p->context);
    const esp_err_t err = cleanup(s, i);
    if (v->error == ESP_OK) v->error = err;
    publish_volume(s, i);
    s->busy = false;
    return v->error;
}

/* Drop the ready indication BEFORE invoking a potentially failing unmount.
 * Keep other successful volumes ready. Order contains only mounted volumes. */
static bool remove_mounted(eg_storage_t *s, size_t i)
{
    for (size_t n = 0; n < s->mounted; ++n) {
        if (s->order[n] != i) continue;
        for (size_t j = n + 1; j < s->mounted; ++j) s->order[j - 1] = s->order[j];
        --s->mounted;
        publish_ready(s);
        return true;
    }
    return false;
}

void eg_storage_quarantine(eg_storage_t *s, size_t i, esp_err_t error, esp_err_t cleanup_error)
{
    (void)remove_mounted(s, i);
    s->volumes[i] = (eg_volume_status_t){.error=error, .cleanup_error=cleanup_error,
                                          .state=EG_VOLUME_QUARANTINED};
    publish_volume(s, i);
}

static esp_err_t unmount_slot(eg_storage_t *s, size_t i)
{
    if (!remove_mounted(s, i)) return ESP_ERR_INVALID_STATE;
    s->volumes[i].error = cleanup(s, i);
    publish_volume(s, i);
    return s->volumes[i].error;
}

esp_err_t eg_storage_unmount(eg_storage_t *s, uint8_t id)
{
    if (!s) return ESP_ERR_INVALID_ARG;
    if (!eg_storage_can_mutate(s)) return ESP_ERR_INVALID_STATE;
    const size_t i = eg_storage_find(s, id);
    if (i == EG_STORAGE_VOLUME_LIMIT) return ESP_ERR_NOT_FOUND;
    eg_volume_status_t *v = &s->volumes[i];
    if (v->state == EG_VOLUME_UNMOUNTED) return ESP_OK;
    if (v->state == EG_VOLUME_QUARANTINED) return v->cleanup_error;
    if (v->state != EG_VOLUME_MOUNTED || eg_fs_has_handles(s, i)) return ESP_ERR_INVALID_STATE;
    s->busy = true;
    const esp_err_t err = unmount_slot(s, i);
    s->busy = false;
    return err;
}

esp_err_t eg_storage_shutdown(eg_storage_t *s)
{
    if (!s) return ESP_ERR_INVALID_ARG;
    if (!s->initialized || s->busy || (s->events && s->events->dispatching)) return ESP_ERR_INVALID_STATE;
    s->busy = true;
    s->running = false;
    while (s->mounted) {
        const size_t i = s->order[s->mounted - 1];
        /* Failed close quarantines/removes the volume instead of unmounting
         * underneath an uncertain native object. Other volumes still stop. */
        if (eg_fs_close_volume(s, i) == ESP_OK) (void)unmount_slot(s, i);
    }
    /* Retain the original cleanup error, including earlier failed mounts. */
    esp_err_t err = ESP_OK;
    for (size_t i = 0; i < s->count; ++i)
        if (s->volumes[i].state == EG_VOLUME_QUARANTINED && err == ESP_OK)
            err = s->volumes[i].cleanup_error;
    s->busy = false;
    return err;
}

bool eg_storage_sleep_quiescent(const eg_storage_t *m)
{
    if (!m || !m->initialized || !m->running || m->busy || m->mounted) return false;
    for (unsigned i=0;i<m->count;++i)
        if (m->volumes[i].state!=EG_VOLUME_UNMOUNTED || m->volumes[i].cleanup_error)
            return false;
    for (unsigned i=0;i<EG_STORAGE_HANDLE_LIMIT;++i)
        if (m->handles[i].token || m->handles[i].native) return false;
    return true;
}
