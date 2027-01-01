#pragma once
/* Private-to-providers FatFs adapter. Native state must be the first member
 * of a provider context, with a stable address until successful cleanup. */
#include "eg_fs.h"
#include "ff.h"
typedef struct {
    FATFS *fs;
    BYTE drive;
    bool attached, mounted, writable, io_failed;
#ifdef EG_LIMIT_CACHE_MAX
    bool fixed_media;
    void *cache_owner;
    unsigned char *cache;
    size_t cached;
    FSIZE_t offset;
#endif
} eg_fat_volume_t;
#define EG_FAT_VOLUME_INIT {.drive=UINT8_MAX}
esp_err_t eg_fat_mount(eg_fat_volume_t *, bool writable);
esp_err_t eg_fat_detach(eg_fat_volume_t *);
esp_err_t eg_fat_format(eg_fat_volume_t *);
extern const eg_fs_ops_t eg_fat_fs_ops;
