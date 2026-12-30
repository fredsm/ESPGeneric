#pragma once
#include "eg_keyboard.h"
#include "eg_ui_input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EG_KEYBOARD_MODAL_IDLE=0, EG_KEYBOARD_MODAL_ACTIVE,
    EG_KEYBOARD_MODAL_CONFIRMED, EG_KEYBOARD_MODAL_CANCELLED
} eg_keyboard_modal_result_t;

/* Caller-owned, zero-initialized context. Keep it and the editor buffers
 * alive until detached; buffers must not overlap this context, router or
 * layout/request storage. No new global context or task. Read result and
 * last_error on the owner task; do not mutate fields or use raw editor
 * mutations while attached. Visible sessions use eg_keyboard_render_open. */
typedef struct {
    eg_ui_input_modal_t binding;
    eg_ui_input_t *router;
    eg_keyboard_t *keyboard;
    eg_keyboard_layout_t layout;
    uint32_t token;
    esp_err_t last_error; /* recoverable edit/validation failure, never text */
    uint8_t result,mode,page,count; /* cached current page, no key table */
    uint16_t revision; /* owner-task activation generation, never text */
    uint8_t present_methods; /* zero for raw adapter; nonzero for painted session */
    bool uppercase; /* cached label state; fits existing padding */
} eg_keyboard_modal_t;

/* Requires an already active router/display and usable caller-supplied
 * viewport within the logical display. Does not start any provider or
 * launch/navigate a tool. Reject invalid geometry before opening editor. */
esp_err_t eg_keyboard_modal_open(eg_keyboard_modal_t *,eg_keyboard_t *,eg_ui_input_t *,
    const eg_keyboard_request_t *,const eg_keyboard_layout_request_t *);
esp_err_t eg_keyboard_modal_close(eg_keyboard_modal_t *);
/* Recompute viewport/font/minima for an attached session. Retains text,
 * mode and casing, resets page/focus, invalidates all old input edges.
 * Changing actual input methods is a new presentation session. */
esp_err_t eg_keyboard_modal_relayout(eg_keyboard_modal_t *,const eg_keyboard_layout_request_t *);
uint8_t eg_keyboard_modal_focus(const eg_keyboard_modal_t *);

#ifdef __cplusplus
}
#endif
