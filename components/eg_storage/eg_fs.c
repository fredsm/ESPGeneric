#include "eg_storage_private.h"
#ifdef EG_LIMIT_FILES_MAX
#include "eg_workload.h"
#endif
#include <string.h>

_Static_assert(EG_STORAGE_HANDLE_LIMIT == 4, "bounded file and directory slots");

/* Do not normalize, copy, or concatenate paths. Reject ambiguous FAT-style
 * aliases (dot/space suffixes), control characters and alternate separators.
 * Non-ASCII bytes are allowed; the concrete provider validates its encoding. */
static bool path_valid(const char *path, bool root, bool single)
{
    if (!path) return false;
    if (!*path) return root;
    size_t start = 0;
    for (size_t i = 0; i <= EG_FS_PATH_MAX; ++i) {
        const unsigned char c = (unsigned char)path[i];
        if (!c || c == '/') {
            if (i == start || path[start] == ' ' || path[i - 1] == ' ' ||
                path[i - 1] == '.') return false;
            if (!c) return true;
            if (single) return false;
            start = i + 1;
        } else if (c < 32 || c == 127 || c == '\\' || c == ':' ||
                   c == '"' || c == '*' || c == '?' || c == '<' ||
                   c == '>' || c == '|') return false;
    }
    return false;
}

bool eg_fs_path_valid(const char *path, bool root)
{
    return path_valid(path, root, false);
}

bool eg_fs_provider_valid(const eg_storage_provider_t *p)
{
    const eg_fs_ops_t *f = p->filesystem;
    return !f || (f->file_open && f->file_close && f->read && f->seek &&
                  f->dir_open && f->dir_close && f->dir_next && f->stat &&
                  (!(p->capabilities & EG_STORAGE_WRITE) ||
                   (f->write && f->mkdir && f->remove && f->rename)));
}

static bool mode_valid(uint8_t mode)
{
    const unsigned access = EG_FS_OPEN_READ | EG_FS_OPEN_WRITE;
    const unsigned options = EG_FS_OPEN_CREATE | EG_FS_OPEN_TRUNCATE |
                             EG_FS_OPEN_APPEND | EG_FS_OPEN_EXCLUSIVE;
    return (mode & access) && !(mode & ~(access | options)) &&
           (!(mode & options) || (mode & EG_FS_OPEN_WRITE)) &&
           (!(mode & EG_FS_OPEN_EXCLUSIVE) || (mode & EG_FS_OPEN_CREATE)) &&
           !((mode & EG_FS_OPEN_TRUNCATE) && (mode & EG_FS_OPEN_APPEND));
}

static esp_err_t volume(eg_storage_t *s, uint8_t id, bool writable, size_t *i)
{
    if (!s) return ESP_ERR_INVALID_ARG;
    if (!eg_storage_can_mutate(s)) return ESP_ERR_INVALID_STATE;
    *i = eg_storage_find(s, id);
    if (*i == EG_STORAGE_VOLUME_LIMIT) return ESP_ERR_NOT_FOUND;
    if (s->volumes[*i].state != EG_VOLUME_MOUNTED) return ESP_ERR_INVALID_STATE;
    if (!s->providers[*i].filesystem || (writable && !s->volumes[*i].writable))
        return ESP_ERR_NOT_SUPPORTED;
    return ESP_OK;
}

static eg_storage_handle_slot_t *lookup(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token, uint8_t kind)
{
    if (!eg_storage_can_mutate(s) || !token || owner == EG_STORAGE_NO_OWNER) return NULL;
    for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n) {
        eg_storage_handle_slot_t *h = &s->handles[n];
        if (h->token == token && h->owner == owner && (!kind || h->kind == kind) &&
            s->volumes[h->volume].state == EG_VOLUME_MOUNTED) return h;
    }
    return NULL;
}

bool eg_fs_has_handles(const eg_storage_t *s, size_t volume_index)
{
    for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n)
        if (s->handles[n].token && s->handles[n].volume == volume_index) return true;
    return false;
}

/* Called with busy held. A failed close may leave native ownership uncertain;
 * preserve the slot and quarantine the volume instead of reusing it. */
static esp_err_t close_slot(eg_storage_t *s, eg_storage_handle_slot_t *h, esp_err_t earlier)
{
    const eg_storage_provider_t *p = &s->providers[h->volume];
    const esp_err_t err = h->kind == EG_FS_FILE
        ? p->filesystem->file_close(p->context, h->native)
        : p->filesystem->dir_close(p->context, h->native);
    if (!err) *h = (eg_storage_handle_slot_t){0};
    else eg_storage_quarantine(s, h->volume, earlier ? earlier : err, err);
    return err;
}

esp_err_t eg_fs_close_volume(eg_storage_t *s, size_t volume_index)
{
    for (;;) {
        eg_storage_handle_slot_t *latest = NULL;
        for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n) {
            eg_storage_handle_slot_t *h = &s->handles[n];
            if (h->token && h->volume == volume_index && (!latest || h->token > latest->token))
                latest = h;
        }
        if (!latest) return ESP_OK;
        const esp_err_t err = close_slot(s, latest, ESP_OK);
        if (err) return err;
    }
}

esp_err_t eg_fs_close_owner(eg_storage_t *s, uint8_t owner)
{
    if (!s || owner == EG_STORAGE_NO_OWNER) return ESP_ERR_INVALID_ARG;
    if (!eg_storage_can_mutate(s)) return ESP_ERR_INVALID_STATE;
    s->busy = true;
    esp_err_t first = ESP_OK;
    for (;;) {
        eg_storage_handle_slot_t *latest = NULL;
        for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n) {
            eg_storage_handle_slot_t *h = &s->handles[n];
            if (!h->token || h->owner != owner) continue;
            const eg_volume_status_t *v = &s->volumes[h->volume];
            if (v->state == EG_VOLUME_QUARANTINED) {
                if (!first) first = v->cleanup_error;
            } else if (v->state == EG_VOLUME_MOUNTED &&
                       (!latest || h->token > latest->token)) latest = h;
        }
        if (!latest) break;
        const esp_err_t err = close_slot(s, latest, ESP_OK);
        if (!first) first = err;
    }
    s->busy = false;
    return first;
}

static esp_err_t open_path(eg_storage_t *s, uint8_t owner, uint8_t id, const char *path, uint8_t mode,
                           uint8_t kind, eg_fs_handle_t *token)
{
    if (!token) return ESP_ERR_INVALID_ARG;
    *token = EG_FS_INVALID_HANDLE;
    if (owner == EG_STORAGE_NO_OWNER || !path_valid(path, kind == EG_FS_DIRECTORY, false) ||
        (kind == EG_FS_FILE && !mode_valid(mode))) return ESP_ERR_INVALID_ARG;
    size_t i;
    esp_err_t err = volume(s, id, (mode & EG_FS_OPEN_WRITE) != 0, &i);
    if (err) return err;
    eg_storage_handle_slot_t *h = NULL;
#ifdef EG_LIMIT_FILES_MAX
    unsigned count = 0;
    for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n) count += !!s->handles[n].token;
    uint64_t limit = eg_work_pressure() ? EG_LIMIT_FILES_MIN :
        EG_WORK_TARGET(FILES, EG_STORAGE_HANDLE_LIMIT, EG_RESOURCE_COUNT);
    if (count >= limit) { eg_work_refused(EG_REFUSE_FILES); return ESP_ERR_NO_MEM; }
#endif
    for (size_t n = 0; n < EG_STORAGE_HANDLE_LIMIT; ++n)
        if (!s->handles[n].token) { h = &s->handles[n]; break; }
    if (!h || s->last_token == UINT32_MAX) return ESP_ERR_NO_MEM;
    const eg_storage_provider_t *p = &s->providers[i];
    s->busy = true;
    *h = (eg_storage_handle_slot_t){.token=++s->last_token, .volume=(uint8_t)i,
                                    .kind=kind, .mode=mode, .owner=owner};
    err = kind == EG_FS_FILE ? p->filesystem->file_open(p->context, path, mode, &h->native)
                             : p->filesystem->dir_open(p->context, path, &h->native);
    if (err) {
        if (h->native) (void)close_slot(s, h, err);
        else *h = (eg_storage_handle_slot_t){0};
    } else if (!h->native) {
        /* A provider claiming success without a valid token cannot prove it
         * has no live native object. Fail closed rather than unmount it. */
        err = ESP_ERR_INVALID_STATE;
        eg_storage_quarantine(s, i, err, err);
    } else *token = h->token;
#ifdef EG_INSPECTOR
    if(!err && (mode&EG_FS_OPEN_WRITE) && eg_storage_watch && eg_storage_watch->service==s)
        eg_storage_watch->revision++;
#endif
    s->busy = false;
    return err;
}

esp_err_t eg_fs_open(eg_storage_t *s, uint8_t owner, uint8_t id, const char *path, uint8_t mode, eg_fs_handle_t *token)
{
    return open_path(s, owner, id, path, mode, EG_FS_FILE, token);
}

esp_err_t eg_fs_dir_open(eg_storage_t *s, uint8_t owner, uint8_t id, const char *path, eg_fs_handle_t *token)
{
    return open_path(s, owner, id, path, 0, EG_FS_DIRECTORY, token);
}

esp_err_t eg_fs_close_after(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token,
                             esp_err_t earlier)
{
    eg_storage_handle_slot_t *h = lookup(s, owner, token, 0);
    if (!h) return ESP_ERR_INVALID_STATE;
    s->busy = true;
    const esp_err_t err = close_slot(s, h, earlier);
    s->busy = false;
    return err;
}

esp_err_t eg_fs_close(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token)
{
    return eg_fs_close_after(s, owner, token, ESP_OK);
}

static esp_err_t transfer(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token, void *rx,
                          const void *tx, bool writing, size_t length, size_t *done)
{
    if (!done) return ESP_ERR_INVALID_ARG;
    *done = 0;
    if (length > EG_FS_IO_MAX || (length && (writing ? !tx : !rx))) return ESP_ERR_INVALID_ARG;
    eg_storage_handle_slot_t *h = lookup(s, owner, token, EG_FS_FILE);
    if (!h) return ESP_ERR_INVALID_STATE;
    if (!(h->mode & (writing ? EG_FS_OPEN_WRITE : EG_FS_OPEN_READ)) ||
        (writing && !s->volumes[h->volume].writable)) return ESP_ERR_NOT_SUPPORTED;
    if (!length) return ESP_OK;
    const eg_storage_provider_t *p = &s->providers[h->volume];
    s->busy = true;
    esp_err_t err = writing ? p->filesystem->write(p->context, h->native, tx, length, done)
                            : p->filesystem->read(p->context, h->native, rx, length, done);
    s->busy = false;
#ifdef EG_INSPECTOR
    if(writing && eg_storage_watch && eg_storage_watch->service==s)eg_storage_watch->revision++;
#endif
    if (*done > length) { *done = 0; err = ESP_ERR_INVALID_STATE; }
    return err;
}

esp_err_t eg_fs_read(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token, void *buffer, size_t length, size_t *done)
{
    return transfer(s, owner, token, buffer, NULL, false, length, done);
}

esp_err_t eg_fs_write(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token, const void *buffer, size_t length, size_t *done)
{
    return transfer(s, owner, token, NULL, buffer, true, length, done);
}

esp_err_t eg_fs_seek(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token, int64_t offset,
                     eg_fs_whence_t whence, uint64_t *position)
{
    if (!position) return ESP_ERR_INVALID_ARG;
    *position = 0;
    if ((unsigned)whence > EG_FS_SEEK_END || (whence == EG_FS_SEEK_SET && offset < 0))
        return ESP_ERR_INVALID_ARG;
    eg_storage_handle_slot_t *h = lookup(s, owner, token, EG_FS_FILE);
    if (!h) return ESP_ERR_INVALID_STATE;
    const eg_storage_provider_t *p = &s->providers[h->volume];
    s->busy = true;
    const esp_err_t err = p->filesystem->seek(p->context, h->native, offset, whence, position);
    s->busy = false;
    if (err) *position = 0;
    return err;
}

static bool info_valid(const eg_fs_info_t *info)
{
    return info->kind == EG_FS_FILE || info->kind == EG_FS_DIRECTORY;
}

esp_err_t eg_fs_dir_next(eg_storage_t *s, uint8_t owner, eg_fs_handle_t token, eg_fs_dirent_t *entry, bool *end)
{
    if (!entry || !end) return ESP_ERR_INVALID_ARG;
    *end = false;
    memset(entry, 0, sizeof(*entry));
    eg_storage_handle_slot_t *h = lookup(s, owner, token, EG_FS_DIRECTORY);
    if (!h) return ESP_ERR_INVALID_STATE;
    const eg_storage_provider_t *p = &s->providers[h->volume];
    s->busy = true;
    esp_err_t err = p->filesystem->dir_next(p->context, h->native, entry, end);
    s->busy = false;
    if (!err && !*end && (!info_valid(&entry->info) || !path_valid(entry->name, false, true)))
        err = ESP_ERR_INVALID_STATE;
    if (err || *end) {
        entry->name[0] = 0;
        entry->info = (eg_fs_info_t){0};
        if (err) *end = false;
    }
    return err;
}

esp_err_t eg_fs_stat(eg_storage_t *s, uint8_t id, const char *path, eg_fs_info_t *info)
{
    if (!info) return ESP_ERR_INVALID_ARG;
    *info = (eg_fs_info_t){0};
    if (!path_valid(path, true, false)) return ESP_ERR_INVALID_ARG;
    size_t i;
    esp_err_t err = volume(s, id, false, &i);
    if (err) return err;
    const eg_storage_provider_t *p = &s->providers[i];
    s->busy = true;
    err = p->filesystem->stat(p->context, path, info);
    s->busy = false;
    if (!err && !info_valid(info)) err = ESP_ERR_INVALID_STATE;
    if (err) *info = (eg_fs_info_t){0};
    return err;
}

enum { MKDIR, REMOVE, RENAME };
static esp_err_t mutate(eg_storage_t *s, uint8_t id, const char *path, const char *to, unsigned op)
{
    if (!path_valid(path, false, false) || (op == RENAME && !path_valid(to, false, false)))
        return ESP_ERR_INVALID_ARG;
    size_t i;
    esp_err_t err = volume(s, id, true, &i);
    if (err) return err;
    /* Without path tracking, do not rename/remove beneath any live handle. */
    if (op != MKDIR && eg_fs_has_handles(s, i)) return ESP_ERR_INVALID_STATE;
    const eg_storage_provider_t *p = &s->providers[i];
    s->busy = true;
    switch (op) {
    case MKDIR: err = p->filesystem->mkdir(p->context, path); break;
    case REMOVE: err = p->filesystem->remove(p->context, path); break;
    default: err = p->filesystem->rename(p->context, path, to); break;
    }
#ifdef EG_INSPECTOR
    if(!err && eg_storage_watch && eg_storage_watch->service==s)eg_storage_watch->revision++;
#endif
    s->busy = false;
    return err;
}

esp_err_t eg_fs_mkdir(eg_storage_t *s, uint8_t id, const char *path)
{
    return mutate(s, id, path, NULL, MKDIR);
}
esp_err_t eg_fs_remove(eg_storage_t *s, uint8_t id, const char *path)
{
    return mutate(s, id, path, NULL, REMOVE);
}
esp_err_t eg_fs_rename(eg_storage_t *s, uint8_t id, const char *from, const char *to)
{
    return mutate(s, id, from, to, RENAME);
}

bool eg_fs_owner_has_handles(const eg_storage_t *s, uint8_t owner)
{
    if (!s || owner==EG_STORAGE_NO_OWNER) return false;
    for (unsigned i=0;i<EG_STORAGE_HANDLE_LIMIT;++i)
        if (s->handles[i].owner==owner && (s->handles[i].token || s->handles[i].native)) return true;
    return false;
}
