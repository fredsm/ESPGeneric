#pragma once
#include "eg_automation_management.h"
/* Explicit install of ONE disabled, non-overwriting reference definition.
 * Request: ID LE16, template 0 manual, 1 boot, 2 interval. */
esp_err_t eg_automation_reference_install(void *,const uint8_t *,size_t,eg_management_value_t *);
