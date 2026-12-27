#pragma once
#include "eg_storage.h"
#include "eg_resources.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_STORAGE_SDMMC_VOLUME 3
/* Metadata-only binding of the single declared SDMMC device. Unbound boards
 * return NULL. This does not initialize a native host, slot or power rail. */
const eg_storage_provider_t *eg_storage_sdmmc_provider(eg_resources_t *, uint8_t owner);
#ifdef __cplusplus
}
#endif
