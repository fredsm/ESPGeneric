#pragma once
#include "eg_ota.h"
#include "esp_partition.h"
/* Internal interface between stage-10 OTA writer and optional activation. */
const esp_partition_t *eg_ota_activation_inactive(const eg_ota_t *ota);
esp_err_t eg_ota_activation_fail(eg_ota_t *ota,esp_err_t error);
esp_err_t eg_ota_activation_quarantine(eg_ota_t *ota,esp_err_t error);
esp_err_t eg_ota_activation_release(eg_ota_t *ota);
esp_err_t eg_ota_power_bind(eg_ota_t *ota,eg_ota_hold_t hold);
