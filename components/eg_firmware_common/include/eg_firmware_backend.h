#pragma once
#include "eg_firmware.h"
/* Internal adapters only. Strategy is bound once, not dynamically switched. */
typedef struct eg_firmware_backend {
    uint8_t strategy;
    esp_err_t (*status)(const eg_firmware_t *,eg_firmware_status_t *);
    esp_err_t (*activate)(eg_firmware_t *,uint32_t,void *,size_t);
    esp_err_t (*accept)(eg_firmware_t *);
    esp_err_t (*reject)(eg_firmware_t *);
} eg_firmware_backend_t;
esp_err_t eg_firmware_bind(eg_firmware_t *firmware,const eg_firmware_backend_t *backend,void *context);
