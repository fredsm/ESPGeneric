#pragma once
#include "eg_display.h"
#ifdef __cplusplus
extern "C" {
#endif
/* All regions must fit; no clipping, allocation, framebuffer or scheduling.
 * Colors are RGB565 native values, RGB888 0xRRGGBB, MONO1 0/1.
 * Scratch is caller-owned and is never retained; up to 3 bytes for fill,
 * text requires a full opaque 6x8 cell (max 144 bytes).
 * Operations may partially update the display on provider failure. */
esp_err_t eg_render_rows(eg_display_t *m, const eg_display_region_t *r,
                         const void *pixels, size_t bytes, size_t stride);
esp_err_t eg_render_fill(eg_display_t *m, const eg_display_region_t *r,
                         uint32_t color, void *scratch, size_t capacity);
esp_err_t eg_render_outline(eg_display_t *m, const eg_display_region_t *r,
                            uint32_t color, void *scratch, size_t capacity);
/* Fixed ASCII uppercase/digits/common punctuation; lowercase maps to upper.
 * Keep text and scratch disjoint. Unsupported ASCII/UTF-8 bytes become '?'. Count is explicit, no wrapping. */
esp_err_t eg_render_text(eg_display_t *m, uint16_t x, uint16_t y,
                        const char *text, size_t count, uint32_t fg, uint32_t bg,
                        void *scratch, size_t capacity);
/* Opaque centered label (or solid panel with count=0). Paint exactly one
 * bounded packet within region at relative cursor x/y; advance on success.
 * Scale 1..4, clipped to complete characters. Cursor starts at zero and
 * completes at y==region.height. No retained buffer or display state. */
esp_err_t eg_render_label_packet(eg_display_t *m,const eg_display_region_t *region,
    const char *text,size_t count,uint8_t scale,uint32_t fg,uint32_t bg,
    void *scratch,size_t capacity,uint16_t *x,uint16_t *y);
#ifdef EG_RENDER_KEYBOARD
/* Keyboard-only exact ASCII and a reserved control glyph (not editor
 * text). Same one-packet bound as label_packet. LEFT aligns the preview;
 * MASK uses '*' without reading text (NULL is valid). CARET inserts a
 * visible cursor cell before the indexed character, including at end.
 * ERROR prefixes '!'. No text copy, heap or changed ordinary font. */
enum { EG_RENDER_KEYBOARD_LEFT=1u,EG_RENDER_KEYBOARD_MASK=2u,
       EG_RENDER_KEYBOARD_CARET=4u,EG_RENDER_KEYBOARD_ERROR=8u };
#define EG_RENDER_KEYBOARD_BACKSPACE 1u /* reserved glyph code, not a flag */
esp_err_t eg_render_keyboard_packet(eg_display_t *,const eg_display_region_t *,
    const char *text,size_t count,uint8_t scale,uint32_t fg,uint32_t bg,
    uint8_t flags,uint16_t caret,void *scratch,size_t capacity,uint16_t *x,uint16_t *y);
#endif
#ifdef __cplusplus
}
#endif
