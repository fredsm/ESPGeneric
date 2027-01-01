#include "eg_storage_flash.h"
#include "eg_storage_fat.h"
#include "esp_partition.h"
#include "wear_levelling.h"
#include "diskio_impl.h"
#include "diskio_wl.h"

#ifndef EG_LAYOUT_DATA
#define EG_LAYOUT_DATA 0x113000u
#define EG_LAYOUT_DATA_BYTES 0x100000u
#endif

typedef struct {
    eg_fat_volume_t fat; /* first member for shared filesystem ops */
    wl_handle_t wl;
    bool registered;
} flash_context_t;

static flash_context_t flash = {.fat=EG_FAT_VOLUME_INIT, .wl=WL_INVALID_HANDLE};

static esp_err_t acquire(flash_context_t *c)
{
#ifdef EG_LIMIT_CACHE_MAX
    c->fat.fixed_media = true;
#endif
    if (c->wl != WL_INVALID_HANDLE || c->registered || c->fat.fs) return ESP_ERR_INVALID_STATE;
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "eg_data");
    if (!partition) return ESP_ERR_NOT_FOUND;
    /* Never operate on settings, factory, alternate or unexpected media. */
    if (partition->address != EG_LAYOUT_DATA || partition->size != EG_LAYOUT_DATA_BYTES ||
        partition->readonly || partition->encrypted) return ESP_ERR_INVALID_STATE;
    esp_err_t err = ff_diskio_get_drive(&c->fat.drive);
    if (err) return err;
    err = wl_mount(partition, &c->wl);
    if (err) return err;
    err = ff_diskio_register_wl_partition(c->fat.drive, c->wl);
    if (!err) c->registered = true;
    return err;
}

static esp_err_t flash_unmount(void *ctx)
{
    flash_context_t *c = ctx;
    esp_err_t err = eg_fat_detach(&c->fat);
    if (err) return err;
    if (c->registered) {
        ff_diskio_unregister(c->fat.drive);
        ff_diskio_clear_pdrv_wl(c->wl);
        c->registered = false;
    }
    if (c->wl != WL_INVALID_HANDLE) {
        err = wl_unmount(c->wl);
        if (err) return err;
        c->wl = WL_INVALID_HANDLE;
    }
    c->fat.drive = FF_DRV_NOT_USED;
    return ESP_OK;
}

static esp_err_t flash_mount(void *ctx, bool writable)
{
    flash_context_t *c = ctx;
    esp_err_t err = acquire(c);
    return err ? err : eg_fat_mount(&c->fat, writable);
}

static esp_err_t flash_format(void *ctx)
{
    flash_context_t *c = ctx;
    esp_err_t err = acquire(c);
    return err ? err : eg_fat_format(&c->fat);
}

static const eg_storage_ops_t lifecycle = {.mount=flash_mount, .unmount=flash_unmount};
static const eg_storage_provider_t provider = {
    .ops=&lifecycle, .context=&flash, .id=EG_STORAGE_FLASH_VOLUME, .kind=EG_STORAGE_FLASH,
    .capabilities=EG_STORAGE_READ | EG_STORAGE_WRITE, .filesystem=&eg_fat_fs_ops, .format=flash_format
};

const eg_storage_provider_t *eg_storage_flash_provider(void)
{
    return &provider;
}
