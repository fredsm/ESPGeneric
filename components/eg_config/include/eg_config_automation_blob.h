#pragma once
#include "eg_config.h"
#include <stddef.h>
/* Narrow private record IO; eg_config remains the sole partition owner.
 * Called only by the optional automation persistence adapter. */
eg_config_status_t eg_config_automation_blob_read(uint8_t *,size_t *,int32_t *error);
int32_t eg_config_automation_blob_write(const uint8_t *,size_t);
