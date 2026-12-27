#pragma once
#include "eg_storage.h"
#include "eg_resources.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_STORAGE_SDSPI_VOLUME 2
/* Bind the single explicitly declared storage-sdspi board device. NULL means
 * no valid board binding; no hardware, claims, allocations or mount at bind.
 * One owner task, one initially unused provider for the firmware lifetime. */
const eg_storage_provider_t *eg_storage_sdspi_provider(eg_resources_t *, uint8_t owner);
#ifdef __cplusplus
}
#endif
