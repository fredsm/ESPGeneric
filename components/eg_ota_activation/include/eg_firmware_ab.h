#pragma once
#include "eg_firmware.h"
#include "eg_ota.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Existing owner-managed OTA context must outlive the facade. */
esp_err_t eg_firmware_ab_bind(eg_firmware_t *firmware,eg_ota_t *ota);
#ifdef __cplusplus
}
#endif
