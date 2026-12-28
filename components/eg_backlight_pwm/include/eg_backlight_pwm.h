#pragma once
#include "eg_presentation.h"
#include "eg_resources.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Singleton reserves LEDC low-speed timer/channel zero. No other LEDC user
 * may share them. Verified GPIO device named backlight, dedicated driver
 * backlight-pwm, output initial physical OFF, externally biased OFF. */
const eg_backlight_provider_t *eg_backlight_pwm_provider(eg_resources_t *, unsigned owner);
#ifdef __cplusplus
}
#endif
