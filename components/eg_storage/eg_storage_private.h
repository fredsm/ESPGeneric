#pragma once
#include "eg_fs.h"

/* Internal shared lifecycle, caller holds the manager busy guard as needed. */
size_t eg_storage_find(const eg_storage_t *, uint8_t id);
void eg_storage_quarantine(eg_storage_t *, size_t volume, esp_err_t error, esp_err_t cleanup);
bool eg_fs_provider_valid(const eg_storage_provider_t *);
bool eg_fs_has_handles(const eg_storage_t *, size_t volume);
esp_err_t eg_fs_close_volume(eg_storage_t *, size_t volume);
/* Internal close preserving a compound operation's first error on quarantine. */
esp_err_t eg_fs_close_after(eg_storage_t *, uint8_t owner, eg_fs_handle_t, esp_err_t earlier);

/* Event callbacks may observe but not mutate storage, like lifecycle. */
static inline bool eg_storage_can_mutate(const eg_storage_t *s)
{
    return s && s->running && !s->busy && !(s->events && s->events->dispatching);
}
