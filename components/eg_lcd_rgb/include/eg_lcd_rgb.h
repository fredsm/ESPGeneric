#pragma once
#include "eg_scanout.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Board-declared, explicit activation only. One native PSRAM frame, no
 * application DMA queue or additional task. Hardware qualification required. */
const eg_display_provider_t *eg_lcd_rgb_provider(eg_resources_t *resources,uint8_t owner);
#ifdef __cplusplus
}
#endif
