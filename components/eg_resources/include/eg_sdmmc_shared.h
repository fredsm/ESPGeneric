#pragma once
#include "eg_resources.h"
#include "esp_err.h"

/* Serialized by the manager task. Slot 0 belongs to storage, slot 1 to
 * ESP-Hosted. Only the SDK call itself may run on a transport worker. */
bool eg_sdmmc_bind(eg_resources_t *registry, uint8_t storage, uint8_t hosted);
bool eg_sdmmc_storage_bound(eg_resources_t *registry, uint8_t owner);
esp_err_t eg_sdmmc_transition(unsigned slot, bool stop);
/* Only before the first native host call, e.g. if the rail is unavailable. */
bool eg_sdmmc_cancel_sd_start(void);
esp_err_t eg_sdmmc_complete(unsigned slot, esp_err_t result);
bool eg_sdmmc_live(unsigned slot);
