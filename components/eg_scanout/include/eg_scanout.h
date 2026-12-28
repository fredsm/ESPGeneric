#pragma once
#include "eg_board.h"
#include "eg_display.h"
#include "eg_resources.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_SCANOUT_PSRAM_RESERVE (256u*1024u)
/* Exactly one native RGB565 frame; no allocation by this component.
 * Plan validates geometry, pixel clock and explicit board memory ceiling.
 * Admit checks actual DMA-capable PSRAM availability before native startup.
 * Writes copy into the SDK-owned frame and flush updated complete rows.
 * Continuous scanout can tear; no VSync wait, queue or retained caller data.
 * Single owner task, no concurrent flash operations or frame writes. */
esp_err_t eg_scanout_plan(const eg_board_scanout_t *t, bool dsi, uint8_t psram_mb, size_t *bytes);
esp_err_t eg_scanout_admit(size_t bytes);
esp_err_t eg_scanout_claim(eg_resources_t *r, uint8_t owner, const eg_resource_key_t *keys, size_t n);
esp_err_t eg_scanout_write(const eg_board_scanout_t *t, void *frame, size_t frame_bytes,
                           const eg_display_region_t *r, const void *pixels, size_t bytes);
#ifdef __cplusplus
}
#endif
