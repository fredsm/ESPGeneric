#pragma once
#include "eg_display.h"
#include "eg_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
/* One board-declared SSD1306 128x64 I2C panel with internal charge pump,
 * address 0x3c/0x3d, standard segment/COM orientation, hardware reset handled
 * by board. No probing. Opens its declared dedicated bus on explicit start.
 * A 1024-byte shadow permits exact arbitrary MONO1 partial writes. */
const eg_display_provider_t *eg_oled_provider(eg_resources_t *resources, uint8_t owner);
#ifdef __cplusplus
}
#endif
