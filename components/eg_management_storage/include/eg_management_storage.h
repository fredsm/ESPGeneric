#pragma once
#include "eg_management.h"
#include "eg_storage.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_MGMT_OP_STORAGE_STATUS UINT16_C(12)
#define EG_MGMT_STORAGE_RECORD 14
#define EG_MGMT_STORAGE_STATUS_MAX (1+EG_STORAGE_VOLUME_LIMIT*EG_MGMT_STORAGE_RECORD)
/* Snapshot only, including unmounted/quarantined volumes. No file handles,
 * paths, provider calls, mount, unmount, format, or filesystem access. */
esp_err_t eg_management_storage_status(void *,const uint8_t *,size_t,eg_management_value_t *);
#ifdef __cplusplus
}
#endif
