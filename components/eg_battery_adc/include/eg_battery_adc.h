#pragma once
#include "eg_battery.h"
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif
/* One boot-local provider; no SDK work or claims until refresh. NULL if
 * board metadata is absent or ineligible. Owner ID is reserved to battery. */
const eg_battery_provider_t *eg_battery_adc_provider(eg_resources_t *r, unsigned owner);
#ifdef __cplusplus
}
#endif
