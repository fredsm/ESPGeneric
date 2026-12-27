#include "eg_storage_flash.h"
#include "eg_fs.h"
#include "esp_partition.h"
#include "wear_levelling.h"
#include "ff.h"
#include "diskio_impl.h"
#include "diskio_wl.h"
#include <stdlib.h>
#include <string.h>

/* No VFS registration, default drive, task, mount or heap allocation at boot.
 * Only the storage manager invokes this descriptor, on its owner task. */
#if FF_MAX_SS != 512 || !FF_FS_TINY || FF_FS_LOCK < EG_STORAGE_HANDLE_LIMIT
#error "internal flash requires bounded FatFs configuration"
#endif
_Static_assert(FF_VOLUMES <= 10 && FF_FS_EXFAT == 0, "single-digit FAT drive prefixes");

typedef struct {
    FATFS *fs;
    wl_handle_t wl;
    BYTE drive;
    bool registered, attached, mounted, writable;
} flash_context_t;

typedef struct {
    FIL file;
    uint8_t mode;
} flash_file_t;

static flash_context_t flash = {.wl=WL_INVALID_HANDLE, .drive=FF_DRV_NOT_USED};

static esp_err_t map_error(FRESULT result)
{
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

static void drive_name(const flash_context_t *c, char out[3])
{
    out[0] = (char)('0' + c->drive);
    out[1] = ':';
    out[2] = '\0';
}

static esp_err_t acquire(flash_context_t *c)
{
    if (c->wl != WL_INVALID_HANDLE || c->registered || c->fs) return ESP_ERR_INVALID_STATE;
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "eg_data");
    if (!partition) return ESP_ERR_NOT_FOUND;
    /* Never operate on settings, factory, alternate or unexpected media. */
    if (partition->address != 0x113000 || partition->size != 0x100000 ||
        partition->readonly || partition->encrypted) return ESP_ERR_INVALID_STATE;
    esp_err_t err = ff_diskio_get_drive(&c->drive);
    if (err) return err;
    err = wl_mount(partition, &c->wl);
    if (err) return err;
    err = ff_diskio_register_wl_partition(c->drive, c->wl);
    if (!err) c->registered = true;
    return err;
}

/* Every acquired resource is unwound in reverse order. If any cleanup fails,
 * leave the remaining ownership intact for the manager to quarantine. */
static esp_err_t flash_unmount(void *ctx)
{
    flash_context_t *c = ctx;
    c->mounted = c->writable = false;
    if (c->attached) {
        char drive[3];
        drive_name(c, drive);
        esp_err_t err = map_error(f_mount(NULL, drive, 0));
        if (err) return err;
        c->attached = false;
    }
    free(c->fs);
    c->fs = NULL;
    if (c->registered) {
        ff_diskio_unregister(c->drive);
        ff_diskio_clear_pdrv_wl(c->wl);
        c->registered = false;
    }
    if (c->wl != WL_INVALID_HANDLE) {
        esp_err_t err = wl_unmount(c->wl);
        if (err) return err;
        c->wl = WL_INVALID_HANDLE;
    }
    c->drive = FF_DRV_NOT_USED;
    return ESP_OK;
}

static esp_err_t flash_mount(void *ctx, bool writable)
{
    flash_context_t *c = ctx;
    esp_err_t err = acquire(c);
    if (err) return err;
    c->fs = calloc(1, sizeof(*c->fs));
    if (!c->fs) return ESP_ERR_NO_MEM;
    char drive[3];
    drive_name(c, drive);
    /* f_mount registers the work area even if immediate mounting fails. */
    c->attached = true;
    err = map_error(f_mount(c->fs, drive, 1));
    if (!err) {
        c->mounted = true;
        c->writable = writable;
    }
    return err;
}

static esp_err_t flash_format(void *ctx)
{
    flash_context_t *c = ctx;
    esp_err_t err = acquire(c);
    if (err) return err;
    char drive[3];
    drive_name(c, drive);
    const MKFS_PARM options = {.fmt=FM_FAT | FM_SFD, .n_fat=2};
    /* One sector of temporary work memory, never held after format. */
    BYTE work[FF_MAX_SS];
    return map_error(f_mkfs(drive, &options, work, sizeof(work)));
}

#define FLASH_PATH_SIZE (EG_FS_PATH_MAX + 4)
static esp_err_t path_for(flash_context_t *c, const char *path, bool root,
                          bool write, char out[FLASH_PATH_SIZE])
{
    if (!c->mounted) return ESP_ERR_INVALID_STATE;
    if (write && !c->writable) return ESP_ERR_NOT_SUPPORTED;
    if (!eg_fs_path_valid(path, root)) return ESP_ERR_INVALID_ARG;
    drive_name(c, out);
    out[2] = '/';
    memcpy(out + 3, path, strlen(path) + 1);
    return ESP_OK;
}

static esp_err_t file_open(void *ctx, const char *path, uint8_t mode, uintptr_t *native)
{
    flash_context_t *c = ctx;
    char name[FLASH_PATH_SIZE];
    *native = 0;
    esp_err_t err = path_for(c, path, false, (mode & EG_FS_OPEN_WRITE) != 0, name);
    if (err) return err;
    flash_file_t *f = calloc(1, sizeof(*f));
    if (!f) return ESP_ERR_NO_MEM;
    BYTE access = (mode & EG_FS_OPEN_READ ? FA_READ : 0) |
                  (mode & EG_FS_OPEN_WRITE ? FA_WRITE : 0);
    if (mode & EG_FS_OPEN_EXCLUSIVE) access |= FA_CREATE_NEW;
    else if (mode & EG_FS_OPEN_CREATE)
        access |= mode & EG_FS_OPEN_TRUNCATE ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    err = map_error(f_open(&f->file, name, access));
    if (err) { free(f); return err; }
    f->mode = mode;
    *native = (uintptr_t)f;
    if ((mode & EG_FS_OPEN_TRUNCATE) && !(mode & EG_FS_OPEN_CREATE))
        return map_error(f_truncate(&f->file));
    if (mode & EG_FS_OPEN_APPEND) return map_error(f_lseek(&f->file, f_size(&f->file)));
    return ESP_OK;
}

static esp_err_t file_close(void *ctx, uintptr_t native)
{
    (void)ctx;
    flash_file_t *f = (flash_file_t *)native;
    esp_err_t err = map_error(f_close(&f->file));
    if (!err) free(f);
    return err;
}

static esp_err_t file_read(void *ctx, uintptr_t native, void *buffer, size_t size, size_t *done)
{
    (void)ctx;
    flash_file_t *f = (flash_file_t *)native;
    UINT n = 0;
    esp_err_t err = map_error(f_read(&f->file, buffer, (UINT)size, &n));
    *done = n;
    return err;
}

static esp_err_t file_write(void *ctx, uintptr_t native, const void *buffer, size_t size, size_t *done)
{
    flash_context_t *c = ctx;
    flash_file_t *f = (flash_file_t *)native;
    *done = 0;
    if (!c->writable || !(f->mode & EG_FS_OPEN_WRITE)) return ESP_ERR_NOT_SUPPORTED;
    if (f->mode & EG_FS_OPEN_APPEND) {
        esp_err_t err = map_error(f_lseek(&f->file, f_size(&f->file)));
        if (err) return err;
        if (f_tell(&f->file) != f_size(&f->file)) return ESP_FAIL;
    }
    UINT n = 0;
    esp_err_t err = map_error(f_write(&f->file, buffer, (UINT)size, &n));
    *done = n;
    return !err && n != size ? ESP_ERR_NO_MEM : err;
}

static esp_err_t file_seek(void *ctx, uintptr_t native, int64_t offset,
                          eg_fs_whence_t whence, uint64_t *position)
{
    (void)ctx;
    flash_file_t *f = (flash_file_t *)native;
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
    esp_err_t err = map_error(f_lseek(&f->file, (FSIZE_t)target));
    if (!err && f_tell(&f->file) != target) err = ESP_FAIL;
    if (!err) *position = target;
    return err;
}

static esp_err_t dir_open(void *ctx, const char *path, uintptr_t *native)
{
    char name[FLASH_PATH_SIZE];
    *native = 0;
    esp_err_t err = path_for(ctx, path, true, false, name);
    if (err) return err;
    FF_DIR *d = calloc(1, sizeof(*d));
    if (!d) return ESP_ERR_NO_MEM;
    err = map_error(f_opendir(d, name));
    if (err) free(d);
    else *native = (uintptr_t)d;
    return err;
}

static esp_err_t dir_close(void *ctx, uintptr_t native)
{
    (void)ctx;
    FF_DIR *d = (FF_DIR *)native;
    esp_err_t err = map_error(f_closedir(d));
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
    (void)ctx;
    FILINFO f;
    esp_err_t err;
    do {
        err = map_error(f_readdir((FF_DIR *)native, &f));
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
    char name[FLASH_PATH_SIZE];
    esp_err_t err = path_for(ctx, path, true, false, name);
    if (err) return err;
    if (!*path) { *info = (eg_fs_info_t){.kind=EG_FS_DIRECTORY}; return ESP_OK; }
    FILINFO f;
    err = map_error(f_stat(name, &f));
    if (!err) info_from(&f, info);
    return err;
}

static esp_err_t mkdir_path(void *ctx, const char *path)
{
    char name[FLASH_PATH_SIZE];
    esp_err_t err = path_for(ctx, path, false, true, name);
    return err ? err : map_error(f_mkdir(name));
}

static esp_err_t remove_path(void *ctx, const char *path)
{
    char name[FLASH_PATH_SIZE];
    esp_err_t err = path_for(ctx, path, false, true, name);
    return err ? err : map_error(f_unlink(name));
}

static esp_err_t rename_path(void *ctx, const char *from, const char *to)
{
    char src[FLASH_PATH_SIZE], dst[FLASH_PATH_SIZE];
    esp_err_t err = path_for(ctx, from, false, true, src);
    if (err) return err;
    err = path_for(ctx, to, false, true, dst);
    return err ? err : map_error(f_rename(src, dst));
}

static const eg_storage_ops_t lifecycle = {.mount=flash_mount, .unmount=flash_unmount};
static const eg_fs_ops_t filesystem = {
    .file_open=file_open, .file_close=file_close, .read=file_read, .write=file_write,
    .seek=file_seek, .dir_open=dir_open, .dir_close=dir_close, .dir_next=dir_next,
    .stat=stat_path, .mkdir=mkdir_path, .remove=remove_path, .rename=rename_path
};
static const eg_storage_provider_t provider = {
    .ops=&lifecycle, .context=&flash, .id=EG_STORAGE_FLASH_VOLUME, .kind=EG_STORAGE_FLASH,
    .capabilities=EG_STORAGE_READ | EG_STORAGE_WRITE, .filesystem=&filesystem, .format=flash_format
};

const eg_storage_provider_t *eg_storage_flash_provider(void)
{
    return &provider;
}
