#pragma once
#include "eg_management.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_MGMT_OP_IDENTITY UINT16_C(2)
#define EG_MGMT_OP_HEALTH UINT16_C(3)
/* Select one immutable text field: project, version, SDK, board, variant,
 * target, architecture (0-6). Bytes are not NUL terminated. MAC excluded. */
esp_err_t eg_system_identity(void *,const uint8_t *,size_t,eg_management_value_t *);
/* Uptime u64, reset u32, configured flash/PSRAM MiB, verified routing,
 * native radio, then internal/PSRAM total/free/minimum/largest u32. LE. */
esp_err_t eg_system_health(void *,const uint8_t *,size_t,eg_management_value_t *);
#ifdef __cplusplus
}
#endif
