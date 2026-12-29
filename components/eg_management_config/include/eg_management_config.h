#pragma once
#include "eg_management.h"
#include "eg_config.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_MGMT_OP_CONFIG UINT16_C(8)
#define EG_MGMT_OP_CONFIG_SAVE UINT16_C(9)
#define EG_MGMT_CONFIG_BYTES 10
#define EG_MGMT_CONFIG_SAVE_BYTES 6
/* Read: schema, status, writable, three saved booleans, signed LE error
 * (four bytes). No new NVS namespace or live apply.
 * Save: expected three booleans then replacement three booleans.
 * Domain result on success: EG_SAVE_OK or EG_SAVE_UNCHANGED (one byte).
 * A stale/read-only/invalid request never opens NVS. Owner task only. */
esp_err_t eg_management_config_read(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_management_config_save(void *,const uint8_t *,size_t,eg_management_value_t *);
#ifdef __cplusplus
}
#endif
