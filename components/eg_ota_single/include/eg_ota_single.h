#pragma once
#include <stdbool.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Trusted owner after quiescing application services; does not restart. */
esp_err_t eg_ota_single_select_recovery(void);
/* True only for the paired 10AI SD recovery ABI, never a legacy factory. */
bool eg_ota_single_sd_auto_available(void);
/* Explicit healthy decision after normal boot; no automatic acceptance. */
esp_err_t eg_ota_single_accept(bool healthy);
#ifdef __cplusplus
}
#endif
