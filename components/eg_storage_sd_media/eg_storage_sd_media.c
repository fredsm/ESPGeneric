#include "eg_storage_sd_media.h"
#include "diskio_impl.h"

/* Two FatFs drive pointers only in builds selecting removable media.
 * Entries are published after native card initialization and cleared on
 * detach. Both providers can share this without global card aliases. */
static eg_sd_media_t *drives[FF_VOLUMES];

static eg_sd_media_t *ready(BYTE drive)
{
    if (drive >= FF_VOLUMES) return NULL;
    eg_sd_media_t *m = drives[drive];
    if (!m || !m->registered || m->fat.drive != drive || !m->card ||
        m->fat.io_failed) return NULL;
    if (!m->owns || !m->owns(m)) {
        m->fat.io_failed = true; /* never resume on a recycled claim */
        return NULL;
    }
    return m;
}

static DSTATUS disk_status_local(BYTE drive)
{
    eg_sd_media_t *m = ready(drive);
    return !m ? STA_NOINIT : m->write_allowed ? 0 : STA_PROTECT;
}

static DRESULT media_result(eg_sd_media_t *m, esp_err_t err)
{
    if (!err) return RES_OK;
    m->fat.io_failed = true;
    return RES_ERROR;
}

static DSTATUS disk_init_local(BYTE drive)
{
    eg_sd_media_t *m = ready(drive);
    if (!m || media_result(m, sdmmc_get_status(m->card)) != RES_OK) return STA_NOINIT;
    return disk_status_local(drive);
}

static bool sectors_valid(const eg_sd_media_t *m, DWORD sector, UINT count)
{
    uint32_t capacity = (uint32_t)m->card->csd.capacity;
    return count && count <= EG_FS_IO_MAX / EG_SD_SECTOR_SIZE &&
           sector < capacity && count <= capacity - sector;
}

static DRESULT disk_read_local(BYTE drive, BYTE *buffer, DWORD sector, UINT count)
{
    eg_sd_media_t *m = ready(drive);
    if (!m) return RES_NOTRDY;
    if (!buffer || !sectors_valid(m, sector, count)) return RES_PARERR;
    return media_result(m, sdmmc_read_sectors(m->card, buffer, sector, count));
}

static DRESULT disk_write_local(BYTE drive, const BYTE *buffer, DWORD sector, UINT count)
{
    eg_sd_media_t *m = ready(drive);
    if (!m) return RES_NOTRDY;
    if (!m->write_allowed) return RES_WRPRT;
    if (!buffer || !sectors_valid(m, sector, count)) return RES_PARERR;
    return media_result(m, sdmmc_write_sectors(m->card, buffer, sector, count));
}

static DRESULT disk_ioctl_local(BYTE drive, BYTE command, void *buffer)
{
    eg_sd_media_t *m = ready(drive);
    if (!m) return RES_NOTRDY;
    switch (command) {
    case CTRL_SYNC: return media_result(m, sdmmc_get_status(m->card));
    case GET_SECTOR_COUNT:
        if (!buffer) return RES_PARERR;
        *(DWORD *)buffer = (DWORD)m->card->csd.capacity;
        return RES_OK;
    case GET_SECTOR_SIZE:
        if (!buffer) return RES_PARERR;
        *(WORD *)buffer = EG_SD_SECTOR_SIZE;
        return RES_OK;
    case GET_BLOCK_SIZE:
        if (!buffer) return RES_PARERR;
        *(DWORD *)buffer = 1;
        return RES_OK;
    default: return RES_PARERR;
    }
}

static const ff_diskio_impl_t disk_ops = {
    .init=disk_init_local, .status=disk_status_local, .read=disk_read_local,
    .write=disk_write_local, .ioctl=disk_ioctl_local
};

bool eg_sd_media_supported(const eg_sd_media_t *m)
{
    return m && m->card && m->card->is_mem && !m->card->is_sdio && !m->card->is_mmc &&
        m->card->csd.sector_size == EG_SD_SECTOR_SIZE && m->card->csd.capacity > 0;
}

esp_err_t eg_sd_media_mount(eg_sd_media_t *m, bool writable,
                            bool (*owns)(const eg_sd_media_t *))
{
    if (!eg_sd_media_supported(m) || !owns) return ESP_ERR_INVALID_ARG;
    if (m->registered || m->fat.fs || m->fat.attached ||
        m->fat.drive >= FF_VOLUMES || drives[m->fat.drive] || !owns(m))
        return ESP_ERR_INVALID_STATE;
    BYTE free_drive;
    /* The transport checked before host initialization. Never overwrite a
     * foreign diskio registration if that slot is no longer free. */
    esp_err_t err = ff_diskio_get_drive(&free_drive);
    if (err || free_drive != m->fat.drive) return ESP_ERR_INVALID_STATE;
    m->owns = owns;
    m->write_allowed = writable;
    m->fat.io_failed = false;
    ff_diskio_register(m->fat.drive, &disk_ops);
    drives[m->fat.drive] = m;
    m->registered = true;
    return eg_fat_mount(&m->fat, writable);
}

esp_err_t eg_sd_media_detach(eg_sd_media_t *m)
{
    if ((!m->registered && (m->fat.fs || m->fat.attached)) ||
        (m->registered && (m->fat.drive >= FF_VOLUMES || drives[m->fat.drive] != m)))
        return ESP_ERR_INVALID_STATE;
    esp_err_t err = eg_fat_detach(&m->fat);
    if (err) return err;
    if (m->registered) {
        ff_diskio_unregister(m->fat.drive);
        drives[m->fat.drive] = NULL;
        m->registered = false;
    }
    m->write_allowed = false;
    m->owns = NULL;
    m->fat.drive = FF_DRV_NOT_USED;
    m->fat.io_failed = false;
    return ESP_OK;
}
