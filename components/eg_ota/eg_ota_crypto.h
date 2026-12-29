#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
/* Internal backend. The native implementation reads only its compiled
 * deployment public key; callers cannot supply trust anchors. */
esp_err_t eg_ota_verify_signature(const uint8_t *message,size_t length,const uint8_t signature[64]);
bool eg_ota_version_parse(const char *version,size_t capacity,uint16_t out[3]);
