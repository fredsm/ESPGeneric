#pragma once
/* Private removable-media adapter shared by SDSPI and SDMMC. Each stable
 * provider context begins with this struct, which begins with FatFs state. */
#include "eg_storage_fat.h"
#include "sdmmc_cmd.h"

typedef struct eg_sd_media {
    eg_fat_volume_t fat;
    sdmmc_card_t *card;
    bool (*owns)(const struct eg_sd_media *);
    bool registered, write_allowed;
} eg_sd_media_t;
#define EG_SD_MEDIA_INIT {.fat=EG_FAT_VOLUME_INIT}
#define EG_SD_SECTOR_SIZE 512u
/* Card metadata allocated by transport; no formatting of removable media. */
bool eg_sd_media_supported(const eg_sd_media_t *);
esp_err_t eg_sd_media_mount(eg_sd_media_t *, bool writable,
                            bool (*owns)(const eg_sd_media_t *));
esp_err_t eg_sd_media_detach(eg_sd_media_t *);
