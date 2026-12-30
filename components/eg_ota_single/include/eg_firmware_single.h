#pragma once
#include "eg_firmware.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Independent factory recovery: no main-application OTA writer or context. */
esp_err_t eg_firmware_single_bind(eg_firmware_t *firmware);
#ifdef __cplusplus
}
#endif
