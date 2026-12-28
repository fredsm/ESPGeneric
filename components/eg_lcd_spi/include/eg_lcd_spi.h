#pragma once
#include "eg_display.h"
#include "eg_board.h"
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_LCD_SPI_TILE_BYTES 1024u
/* Bind an immutable board-declared panel, never activate hardware at boot.
 * Dedicated SPI controller, active-low CS and reset, one DMA tile allocated
 * only on start. Same owner-task/registry as the other hardware providers.
 * One provider per boot; context and pending native storage outlive calls.
 * No generic pin assignment, automatic detection or backlight control. */
const eg_display_provider_t *eg_lcd_spi_provider(eg_resources_t *resources, uint8_t owner);

#ifdef __cplusplus
}
#endif
