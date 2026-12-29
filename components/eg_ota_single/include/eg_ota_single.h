#pragma once
#include <stdbool.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Trusted owner after quiescing application services; does not restart. */
esp_err_t eg_ota_single_select_recovery(void);
/* Explicit healthy decision after normal boot; no automatic acceptance. */
esp_err_t eg_ota_single_accept(bool healthy);
#ifdef __cplusplus
}
#endif
