#pragma once
#include "eg_ui.h"
#include "eg_input.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_UI_FOCUS_NONE UINT8_MAX
/* Immutable map, zero disables an action. NULL uses 1=select, 2=back,
 * 3=home, 4=previous, 5=next. Nonzero codes must be unique and <=INT16_MAX. */
typedef struct { uint16_t select, back, home, previous, next; } eg_ui_keymap_t;
/* Optional current-view sink for unclaimed gestures/keys/rotation. Raw touch
 * edges are never forwarded. Event memory is borrowed only during this call.
 * No pump reentry. Sink may explicitly navigate or act through tool APIs. */
typedef esp_err_t (*eg_ui_view_input_t)(void *context,uint16_t tool,const eg_input_event_t *event);

#ifdef EG_UI_INPUT_MODAL
/* Optional modal adapter; compiled only with the keyboard feature. The
 * existing router owns edge latches and queue consumption. Callbacks are
 * synchronous and MUST NOT reenter the router or navigate the parent.
 * count=0 means ownership is no longer usable; close must be idempotent. */
enum { EG_UI_MODAL_TOUCH=1u, EG_UI_MODAL_PHYSICAL=2u };
typedef struct {
    uint8_t (*count)(void *context);
    bool (*hit)(void *context,uint16_t x,uint16_t y,uint8_t *index);
    esp_err_t (*activate)(void *context,uint8_t index,bool *changed);
    esp_err_t (*close)(void *context);
} eg_ui_input_modal_ops_t;
typedef struct {
    const eg_ui_input_modal_ops_t *ops;
    void *context;
    uint8_t methods,parent_focus;
} eg_ui_input_modal_t;
#endif

typedef struct {
    eg_ui_t *ui;
    eg_input_t *input;
    const eg_ui_keymap_t *keys;
    eg_ui_view_input_t view;
    void *context;
    uint32_t revision;
    uint16_t up_x,up_y;
    uint8_t focus,origin,phase,touch_source,stale;
    uint8_t pressed[3]; /* independent button, encoder, virtual key latches */
    bool initialized,active,busy;
#ifdef EG_UI_INPUT_MODAL
    eg_ui_input_modal_t *modal;
    bool in_view;
    bool shell; /* owner routes raw events, except while a keyboard modal owns input */
#endif
} eg_ui_input_t;

/* The existing owner task is the sole queue consumer while active.
 * No provider startup, hardware claims, task, timer, queue or polling here.
 * Explicitly stop before suspending a display, handing off the queue, or
 * changing presentation sessions. Start requires active display and empty queue.
 * Inactive/no-provider routing never consumes the headless input queue. */
esp_err_t eg_ui_input_init(eg_ui_input_t *router,eg_ui_t *ui,eg_input_t *input,
                           const eg_ui_keymap_t *keys,eg_ui_view_input_t view,void *context);
esp_err_t eg_ui_input_start(eg_ui_input_t *router);
esp_err_t eg_ui_input_stop(eg_ui_input_t *router);
esp_err_t eg_ui_input_shutdown(eg_ui_input_t *router);
/* Consume at most min(budget, queue length at entry, EG_INPUT_CAPACITY).
 * No callback-generated event is processed in the same call. On a sink
 * error the consumed event is not replayed; remaining events stay queued.
 * External route changes invalidate queued events at the next boundary.
 * processed is mandatory and includes stale/ignored events. */
esp_err_t eg_ui_input_pump(eg_ui_input_t *router,uint8_t budget,uint8_t *processed);
#ifdef EG_UI_INPUT_MODAL
/* Attach from the owner task or the existing parent view sink. All queued
 * events and edge latches crossing a modal boundary are invalidated.
 * Closing restores the previous focus only if the parent route is unchanged.
 * Refresh is for a new geometry/page generation, not ordinary text edits. */
bool eg_ui_input_modal_ready(const eg_ui_input_t *);
esp_err_t eg_ui_input_modal_attach(eg_ui_input_t *,eg_ui_input_modal_t *);
esp_err_t eg_ui_input_modal_close(eg_ui_input_t *,eg_ui_input_modal_t *);
esp_err_t eg_ui_input_modal_refresh(eg_ui_input_t *,eg_ui_input_modal_t *);
uint8_t eg_ui_input_modal_focus(const eg_ui_input_t *,const eg_ui_input_modal_t *);
#endif
/* Focus is a current Home grid cell; NONE on modal/tool views, inactive or empty. */
uint8_t eg_ui_input_focus(const eg_ui_input_t *router);

#ifdef __cplusplus
}
#endif
