#pragma once
#include "eg_keyboard_modal.h"
#include "eg_ui_render.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Caller-owned presentation progress only. Reuse EG_UI_RENDER_SCRATCH;
 * no full framebuffer, persistent text copy, per-key array or task. */
typedef struct {
    uint64_t dirty;
    eg_keyboard_layout_t layout;
    eg_keyboard_rect_t preview;
    uint32_t token;
    uint16_t revision,x,y;
    uint8_t region,mode,page,focus;
    bool uppercase,valid,full_clear;
} eg_keyboard_render_t;

/* The supplied viewport includes the preview. Reserve an adaptive top
 * strip, then choose existing keyboard geometry for the remainder.
 * Uses actual 6x8 bitmap font or larger metrics. Full-screen modal clears
 * the parent; no input actions until its complete first/page paint.
 * Contexts and buffers remain caller-owned for the entire presentation. */
/* Geometry-only preflight: no editor, renderer or router state changes. */
bool eg_keyboard_render_fits(const eg_keyboard_layout_request_t *);
esp_err_t eg_keyboard_render_open(eg_keyboard_render_t *,eg_keyboard_modal_t *,
    eg_keyboard_t *,eg_ui_input_t *,const eg_keyboard_request_t *,const eg_keyboard_layout_request_t *);
esp_err_t eg_keyboard_render_relayout(eg_keyboard_render_t *,eg_keyboard_modal_t *,const eg_keyboard_layout_request_t *);
/* Render either the active visible keyboard OR the existing parent
 * (never both). On close invalidate parent for a complete restoration.
 * A render fault cancels/wipes the modal. At most PACKET_LIMIT writes per
 * step; no input event is consumed by the renderer. */
esp_err_t eg_keyboard_render_step(eg_keyboard_render_t *,eg_keyboard_modal_t *,eg_ui_render_t *,
    uint8_t parent_focus,uint8_t budget,void *scratch,size_t capacity,bool *pending);

#ifdef __cplusplus
}
#endif
