#include "eg_storage_fat.h"
#include <stdlib.h>
#include <string.h>
#if defined(EG_STORAGE_RESERVE) || defined(EG_LIMIT_CACHE_MAX) || defined(EG_LIMIT_TRANSFER_MAX)
#include "eg_workload.h"
#endif

#if FF_MAX_SS != 512 || FF_MIN_SS != 512 || !FF_FS_TINY || FF_FS_LOCK != EG_STORAGE_HANDLE_LIMIT
#error "storage requires bounded FatFs configuration"
#endif
_Static_assert(FF_VOLUMES == EG_STORAGE_VOLUME_LIMIT && FF_FS_EXFAT == 0,
               "fixed two FAT drive slots, no exFAT");

typedef struct {
    FIL file;
    uint8_t mode;
} fat_file_t;

static esp_err_t map_error(eg_fat_volume_t *c, FRESULT result)
{
    /* A media/structural fault invalidates subsequent cached operations.
     * Keep cleanup callable; only a confirmed detach/remount clears it. */
    if (result == FR_DISK_ERR || result == FR_INT_ERR || result == FR_NOT_READY)
        c->io_failed = true;
    switch (result) {
    case FR_OK: return ESP_OK;
    case FR_NO_FILE: case FR_NO_PATH: case FR_NO_FILESYSTEM: return ESP_ERR_NOT_FOUND;
    case FR_INVALID_NAME: case FR_INVALID_PARAMETER: return ESP_ERR_INVALID_ARG;
    case FR_EXIST: case FR_INVALID_OBJECT: case FR_LOCKED:
    case FR_INVALID_DRIVE: case FR_NOT_ENABLED: case FR_NOT_READY: return ESP_ERR_INVALID_STATE;
    case FR_DENIED: case FR_WRITE_PROTECTED: return ESP_ERR_NOT_SUPPORTED;
    case FR_NOT_ENOUGH_CORE: case FR_TOO_MANY_OPEN_FILES: return ESP_ERR_NO_MEM;
    case FR_TIMEOUT: return ESP_ERR_TIMEOUT;
    default: return ESP_FAIL;
    }
}

static void drive_name(const eg_fat_volume_t *c, char out[3])
{
    out[0] = (char)('0' + c->drive);
    out[1] = ':';
    out[2] = '\0';
}

#ifdef EG_STORAGE_RESERVE
/* Account for every file on this volume, including data predating the mount.
 * Directory expansion can consume two clusters for a full LFN entry set. */
static esp_err_t space(eg_fat_volume_t *c, uint64_t before, uint64_t after, unsigned metadata)
{
    char drive[3];
    drive_name(c, drive);
    FATFS *fs = NULL;
    DWORD free_clusters = 0;
    esp_err_t err = map_error(c, f_getfree(drive, &free_clusters, &fs));
    if (err) return err;
    if (!fs || fs != c->fs || !fs->csize || fs->n_fatent < 2 ||
        free_clusters > fs->n_fatent - 2) return ESP_ERR_INVALID_STATE;
    uint64_t cluster = (uint64_t)fs->csize * FF_MAX_SS;
    uint64_t capacity = (fs->n_fatent - 2) * cluster;
    uint64_t used = capacity - free_clusters * cluster;
    uint64_t usable = capacity > EG_STORAGE_RESERVE ? capacity - EG_STORAGE_RESERVE : 0;
#ifdef EG_LIMIT_VOLUME_MAX
    uint64_t quota = EG_WORK_TARGET(VOLUME, usable, EG_RESOURCE_BYTES);
    if (quota < usable) usable = quota;
#endif
    uint64_t from = (before + cluster - 1) / cluster;
    uint64_t to = (after + cluster - 1) / cluster;
    uint64_t growth = (metadata + (to > from ? to - from : 0)) * cluster;
    if (used <= usable && growth <= usable - used) return ESP_OK;
    eg_work_refused(EG_REFUSE_STORAGE);
    return ESP_ERR_NO_MEM;
}
#endif

static size_t transfer_limit(size_t size)
{
#ifdef EG_LIMIT_TRANSFER_MAX
    size_t step = eg_work_pressure() ? EG_LIMIT_TRANSFER_MIN :
        EG_WORK_TARGET(TRANSFER, EG_FS_IO_MAX, EG_RESOURCE_BYTES);
    if (size > step) size = step;
#endif
    return size;
}

#ifdef EG_LIMIT_CACHE_MAX
/* One disposable read window per fixed volume, shared across all handles. */
static void drop_cache(eg_fat_volume_t *c, bool reclaimed)
{
    if(c->cache) eg_work_cache(-(int)EG_WORK_TARGET(CACHE, EG_FS_IO_MAX, EG_RESOURCE_BYTES),reclaimed);
    free(c->cache);
    c->cache = NULL;
    c->cache_owner = NULL;
    c->cached = 0;
}
#endif

esp_err_t eg_fat_detach(eg_fat_volume_t *c)
{
    c->mounted = c->writable = false;
    if (c->attached) {
        char drive[3];
        drive_name(c, drive);
        esp_err_t err = map_error(c, f_mount(NULL, drive, 0));
        if (err) return err;
        c->attached = false;
    }
#ifdef EG_LIMIT_CACHE_MAX
    drop_cache(c,false);
#endif
    free(c->fs);
    c->fs = NULL;
    c->io_failed = false;
    return ESP_OK;
}

esp_err_t eg_fat_mount(eg_fat_volume_t *c, bool writable)
{
    if (c->fs || c->attached || c->drive >= FF_VOLUMES) return ESP_ERR_INVALID_STATE;
    c->fs = calloc(1, sizeof(*c->fs));
    if (!c->fs) return ESP_ERR_NO_MEM;
    char drive[3];
    drive_name(c, drive);
    c->attached = true; /* immediate mount failure can still register the work area */
    esp_err_t err = map_error(c, f_mount(c->fs, drive, 1));
    if (!err) {
        c->mounted = true;
        c->writable = writable;
    }
    return err;
}

esp_err_t eg_fat_format(eg_fat_volume_t *c)
{
    if (c->fs || c->attached || c->drive >= FF_VOLUMES) return ESP_ERR_INVALID_STATE;
    char drive[3];
    drive_name(c, drive);
    const MKFS_PARM options = {.fmt=FM_FAT | FM_SFD, .n_fat=2};
    BYTE work[FF_MAX_SS];
    return map_error(c, f_mkfs(drive, &options, work, sizeof(work)));
}

#define FAT_PATH_SIZE (EG_FS_PATH_MAX + 4)
static esp_err_t path_for(eg_fat_volume_t *c, const char *path, bool root,
                          bool write, char out[FAT_PATH_SIZE])
{
    if (!c->mounted || c->io_failed) return ESP_ERR_INVALID_STATE;
    if (write && !c->writable) return ESP_ERR_NOT_SUPPORTED;
    if (!eg_fs_path_valid(path, root)) return ESP_ERR_INVALID_ARG;
    drive_name(c, out);
    out[2] = '/';
    memcpy(out + 3, path, strlen(path) + 1);
    return ESP_OK;
}

static esp_err_t file_open(void *ctx, const char *path, uint8_t mode, uintptr_t *native)
{
    eg_fat_volume_t *c = ctx;
    char name[FAT_PATH_SIZE];
    *native = 0;
    esp_err_t err = path_for(c, path, false, (mode & EG_FS_OPEN_WRITE) != 0, name);
    if (err) return err;
#ifdef EG_STORAGE_RESERVE
    if (mode & (EG_FS_OPEN_CREATE | EG_FS_OPEN_TRUNCATE)) {
        /* Check a complete maximum-size persistence record before truncation. */
        err = space(c, 0, (mode & EG_FS_OPEN_TRUNCATE) ? EG_FS_IO_MAX + 16 : 0, 2);
        if (err) return err;
    }
#endif
    fat_file_t *f = calloc(1, sizeof(*f));
    if (!f) return ESP_ERR_NO_MEM;
    BYTE access = (mode & EG_FS_OPEN_READ ? FA_READ : 0) |
                  (mode & EG_FS_OPEN_WRITE ? FA_WRITE : 0);
    if (mode & EG_FS_OPEN_EXCLUSIVE) access |= FA_CREATE_NEW;
    else if (mode & EG_FS_OPEN_CREATE)
        access |= mode & EG_FS_OPEN_TRUNCATE ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    err = map_error(ctx, f_open(&f->file, name, access));
    if (err) { free(f); return err; }
    f->mode = mode;
    *native = (uintptr_t)f;
    if ((mode & EG_FS_OPEN_TRUNCATE) && !(mode & EG_FS_OPEN_CREATE))
        return map_error(ctx, f_truncate(&f->file));
    if (mode & EG_FS_OPEN_APPEND) return map_error(ctx, f_lseek(&f->file, f_size(&f->file)));
    return ESP_OK;
}

static esp_err_t file_close(void *ctx, uintptr_t native)
{
    fat_file_t *f = (fat_file_t *)native;
    esp_err_t err = map_error(ctx, f_close(&f->file));
    if (!err) {
#ifdef EG_LIMIT_CACHE_MAX
        if (((eg_fat_volume_t *)ctx)->cache_owner == f) drop_cache(ctx,false);
#endif
        free(f);
    }
    return err;
}

static esp_err_t file_read(void *ctx, uintptr_t native, void *buffer, size_t size, size_t *done)
{
    if (((eg_fat_volume_t *)ctx)->io_failed) return ESP_ERR_INVALID_STATE;
    fat_file_t *f = (fat_file_t *)native;
    *done = 0;
#ifdef EG_LIMIT_CACHE_MAX
    eg_fat_volume_t *c = ctx;
    bool limited = eg_work_pressure();
    size_t limit = c->fixed_media && !(f->mode & EG_FS_OPEN_WRITE) && !limited
        ? EG_WORK_TARGET(CACHE, EG_FS_IO_MAX, EG_RESOURCE_BYTES) : 0;
    FSIZE_t start = f_tell(&f->file);
    if (!limit) drop_cache(c,limited);
    if (c->cache_owner == f && c->cached && start >= c->offset && start - c->offset < c->cached &&
        size <= c->cached - (start - c->offset)) {
        esp_err_t err = map_error(ctx, f_lseek(&f->file, start + size));
        if (err || f_tell(&f->file) != start + size) return err ? err : ESP_FAIL;
        memcpy(buffer, c->cache + (start - c->offset), size);
        *done = size;
        return ESP_OK;
    }
#endif
    while (*done < size) {
        size_t part = transfer_limit(size - *done);
        UINT n = 0;
        esp_err_t err = map_error(ctx, f_read(&f->file, (unsigned char *)buffer + *done, (UINT)part, &n));
        if (n > part) return ESP_FAIL;
        *done += n;
        if (err) return err;
        if (n < part) break;
    }
#ifdef EG_LIMIT_CACHE_MAX
    if (limit && *done) {
        if (!c->cache && !eg_work_pressure()) {
            c->cache = malloc(limit);
            if (c->cache) eg_work_cache((int)limit,false);
            else eg_work_refused(EG_REFUSE_CACHE);
        }
        if (c->cache) {
            c->cache_owner = f;
            c->offset = start;
            c->cached = *done < limit ? *done : limit;
            memcpy(c->cache, buffer, c->cached);
        }
    }
#endif
    return ESP_OK;
}

static esp_err_t file_write(void *ctx, uintptr_t native, const void *buffer, size_t size, size_t *done)
{
    eg_fat_volume_t *c = ctx;
    fat_file_t *f = (fat_file_t *)native;
    *done = 0;
    if (c->io_failed) return ESP_ERR_INVALID_STATE;
    if (!c->writable || !(f->mode & EG_FS_OPEN_WRITE)) return ESP_ERR_NOT_SUPPORTED;
    if (f->mode & EG_FS_OPEN_APPEND) {
        esp_err_t err = map_error(ctx, f_lseek(&f->file, f_size(&f->file)));
        if (err) return err;
        if (f_tell(&f->file) != f_size(&f->file)) return ESP_FAIL;
    }
#ifdef EG_STORAGE_RESERVE
    esp_err_t check = space(c, f_size(&f->file), (uint64_t)f_tell(&f->file) + size, 0);
    if (check) return check;
#endif
    while (*done < size) {
        size_t part = transfer_limit(size - *done);
        UINT n = 0;
        esp_err_t err = map_error(ctx, f_write(&f->file, (const unsigned char *)buffer + *done, (UINT)part, &n));
        if (n > part) return ESP_FAIL;
        *done += n;
        if (err || n != part) return err ? err : ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static esp_err_t file_seek(void *ctx, uintptr_t native, int64_t offset,
                          eg_fs_whence_t whence, uint64_t *position)
{
    if (((eg_fat_volume_t *)ctx)->io_failed) return ESP_ERR_INVALID_STATE;
    fat_file_t *f = (fat_file_t *)native;
    uint64_t base;
    switch (whence) {
    case EG_FS_SEEK_SET: base = 0; break;
    case EG_FS_SEEK_CUR: base = f_tell(&f->file); break;
    case EG_FS_SEEK_END: base = f_size(&f->file); break;
    default: return ESP_ERR_INVALID_ARG;
    }
    /* No implicit file growth, negative wrap, or silent FatFs clipping. */
    uint64_t target;
    if (offset < 0) {
        uint64_t magnitude = (uint64_t)(-(offset + 1)) + 1;
        if (magnitude > base) return ESP_ERR_INVALID_ARG;
        target = base - magnitude;
    } else target = base + (uint64_t)offset;
    if (target > f_size(&f->file)) return ESP_ERR_INVALID_ARG;
    esp_err_t err = map_error(ctx, f_lseek(&f->file, (FSIZE_t)target));
    if (!err && f_tell(&f->file) != target) err = ESP_FAIL;
    if (!err) *position = target;
    return err;
}

static esp_err_t dir_open(void *ctx, const char *path, uintptr_t *native)
{
    char name[FAT_PATH_SIZE];
    *native = 0;
    esp_err_t err = path_for(ctx, path, true, false, name);
    if (err) return err;
    FF_DIR *d = calloc(1, sizeof(*d));
    if (!d) return ESP_ERR_NO_MEM;
    err = map_error(ctx, f_opendir(d, name));
    if (err) free(d);
    else *native = (uintptr_t)d;
    return err;
}

static esp_err_t dir_close(void *ctx, uintptr_t native)
{
    FF_DIR *d = (FF_DIR *)native;
    esp_err_t err = map_error(ctx, f_closedir(d));
    if (!err) free(d);
    return err;
}

static void info_from(const FILINFO *f, eg_fs_info_t *info)
{
    info->kind = f->fattrib & AM_DIR ? EG_FS_DIRECTORY : EG_FS_FILE;
    info->size = info->kind == EG_FS_DIRECTORY ? 0 : f->fsize;
}

static esp_err_t dir_next(void *ctx, uintptr_t native, eg_fs_dirent_t *entry, bool *end)
{
    if (((eg_fat_volume_t *)ctx)->io_failed) return ESP_ERR_INVALID_STATE;
    FILINFO f;
    esp_err_t err;
    do {
        err = map_error(ctx, f_readdir((FF_DIR *)native, &f));
        if (err) return err;
        if (!f.fname[0]) { *end = true; return ESP_OK; }
    } while (!strcmp(f.fname, ".") || !strcmp(f.fname, ".."));
    size_t len = strlen(f.fname);
    if (len > EG_FS_NAME_MAX || !eg_fs_path_valid(f.fname, false) || strchr(f.fname, '/'))
        return ESP_ERR_INVALID_ARG;
    memcpy(entry->name, f.fname, len + 1);
    info_from(&f, &entry->info);
    *end = false;
    return ESP_OK;
}

static esp_err_t stat_path(void *ctx, const char *path, eg_fs_info_t *info)
{
    char name[FAT_PATH_SIZE];
    esp_err_t err = path_for(ctx, path, true, false, name);
    if (err) return err;
    if (!*path) { *info = (eg_fs_info_t){.kind=EG_FS_DIRECTORY}; return ESP_OK; }
    FILINFO f;
    err = map_error(ctx, f_stat(name, &f));
    if (!err) info_from(&f, info);
    return err;
}

static esp_err_t mkdir_path(void *ctx, const char *path)
{
    char name[FAT_PATH_SIZE];
    esp_err_t err = path_for(ctx, path, false, true, name);
#ifdef EG_STORAGE_RESERVE
    if (!err) err = space(ctx, 0, 0, 3);
#endif
    return err ? err : map_error(ctx, f_mkdir(name));
}

static esp_err_t remove_path(void *ctx, const char *path)
{
    char name[FAT_PATH_SIZE];
    esp_err_t err = path_for(ctx, path, false, true, name);
    return err ? err : map_error(ctx, f_unlink(name));
}

static esp_err_t rename_path(void *ctx, const char *from, const char *to)
{
    char src[FAT_PATH_SIZE], dst[FAT_PATH_SIZE];
    esp_err_t err = path_for(ctx, from, false, true, src);
    if (err) return err;
    err = path_for(ctx, to, false, true, dst);
#ifdef EG_STORAGE_RESERVE
    if (!err) err = space(ctx, 0, 0, 2);
#endif
    return err ? err : map_error(ctx, f_rename(src, dst));
}

#ifdef EG_INSPECTOR
static esp_err_t inspect_space(void *context,uint64_t *total,uint64_t *available,uint64_t *writable)
{
    eg_fat_volume_t *c=context;
    char drive[3];
    drive_name(c,drive);
    FATFS *fs=NULL;
    DWORD clusters=0;
    esp_err_t e=map_error(c,f_getfree(drive,&clusters,&fs));
    if(e)return e;
    if(!fs || fs!=c->fs || fs->n_fatent<2 || clusters>fs->n_fatent-2)return ESP_ERR_INVALID_STATE;
    uint64_t size=(uint64_t)fs->csize*FF_MAX_SS;
    *total=(fs->n_fatent-2)*size;
    *available=clusters*size;
    uint64_t limit=*total,used=limit-*available;
#ifdef EG_STORAGE_RESERVE
    limit=limit>EG_STORAGE_RESERVE?limit-EG_STORAGE_RESERVE:0;
#ifdef EG_LIMIT_VOLUME_MAX
    uint64_t quota=EG_WORK_TARGET(VOLUME,limit,EG_RESOURCE_BYTES);
    if(quota<limit)limit=quota;
#endif
#endif
    *writable=c->writable && limit>used?limit-used:0;
    return ESP_OK;
}
#endif
const eg_fs_ops_t eg_fat_fs_ops = {
#ifdef EG_INSPECTOR
    .space=inspect_space,
#endif
    .file_open=file_open, .file_close=file_close, .read=file_read, .write=file_write,
    .seek=file_seek, .dir_open=dir_open, .dir_close=dir_close, .dir_next=dir_next,
    .stat=stat_path, .mkdir=mkdir_path, .remove=remove_path, .rename=rename_path
};
