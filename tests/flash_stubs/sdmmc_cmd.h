#pragma once
#include "flash_sdk.h"
typedef struct { int slot, max_freq_khz; unsigned flags; } sdmmc_host_t;
typedef struct {
    struct { int capacity, sector_size; } csd;
    bool is_mem, is_mmc, is_sdio;
} sdmmc_card_t;
esp_err_t sdmmc_card_init(const sdmmc_host_t *, sdmmc_card_t *);
esp_err_t sdmmc_get_status(sdmmc_card_t *);
esp_err_t sdmmc_read_sectors(sdmmc_card_t *, void *, size_t, size_t);
esp_err_t sdmmc_write_sectors(sdmmc_card_t *, const void *, size_t, size_t);
