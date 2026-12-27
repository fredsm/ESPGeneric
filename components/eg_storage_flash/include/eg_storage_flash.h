#pragma once
#include "eg_storage.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_STORAGE_FLASH_VOLUME 1
/* Single internal-flash provider; borrow its immutable descriptor at init. */
const eg_storage_provider_t *eg_storage_flash_provider(void);
#ifdef __cplusplus
}
#endif
