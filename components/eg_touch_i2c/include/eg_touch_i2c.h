#pragma once
#include "eg_touch.h"
#include "eg_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
const eg_touch_provider_t *eg_touch_i2c_provider(eg_resources_t *resources, uint8_t owner);
#ifdef __cplusplus
}
#endif
