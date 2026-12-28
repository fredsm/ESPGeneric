#pragma once
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_INPUT_CAPACITY 8u
typedef enum { EG_INPUT_BUTTON=1, EG_INPUT_ENCODER, EG_INPUT_TOUCH, EG_INPUT_VIRTUAL } eg_input_source_t;
typedef enum { EG_INPUT_PRESS=1, EG_INPUT_RELEASE, EG_INPUT_ROTATE,
               EG_INPUT_TOUCH_DOWN, EG_INPUT_TOUCH_MOVE, EG_INPUT_TOUCH_UP,
               EG_INPUT_LONG_PRESS, EG_INPUT_TOUCH_CANCEL, EG_INPUT_TAP, EG_INPUT_TOUCH_HOLD,
               EG_INPUT_SWIPE_LEFT, EG_INPUT_SWIPE_RIGHT, EG_INPUT_SWIPE_UP, EG_INPUT_SWIPE_DOWN } eg_input_kind_t;
/* Key code is positive value (press/release); rotate is signed nonzero steps.
 * Coordinates are used only for touch, whose value is zero. */
typedef struct { uint16_t x, y; int16_t value; uint8_t kind, source; } eg_input_event_t;
typedef struct { uint16_t rejected; uint8_t pending; bool running; } eg_input_status_t;
typedef struct {
    eg_capabilities_t *caps;
    eg_event_bus_t *events;
    eg_input_event_t queue[EG_INPUT_CAPACITY];
    uint16_t rejected;
    uint8_t head, count;
    bool initialized, running;
} eg_input_t;

/* Owner-task only, no ISR or event-dispatch mutation. The input service is
 * ready on init, not a claim that any physical provider is installed. */
esp_err_t eg_input_init(eg_input_t *m, eg_capabilities_t *caps, eg_event_bus_t *events);
/* Consecutive touch moves replace the newest move. A full queue rejects new
 * events with ESP_ERR_NO_MEM (saturating count); never overwrite edges.
 * Producers must handle backpressure; no implicit repeat. */
esp_err_t eg_input_submit(eg_input_t *m, const eg_input_event_t *event);
/* Atomic two-edge insertion, no coalescing. Used for UP + recognized gesture;
 * on backpressure neither edge is inserted. */
esp_err_t eg_input_submit_pair(eg_input_t *m, const eg_input_event_t *first, const eg_input_event_t *second);
/* Producer-side mutation guard; same owner-task requirement as submit. */
static inline bool eg_input_writable(const eg_input_t *m)
{
    return m && m->initialized && m->running && !(m->events && m->events->dispatching);
}
/* Empty returns ESP_ERR_NOT_FOUND and leaves output unchanged. */
esp_err_t eg_input_take(eg_input_t *m, eg_input_event_t *out);
esp_err_t eg_input_status(const eg_input_t *m, eg_input_status_t *out);
esp_err_t eg_input_shutdown(eg_input_t *m);

#ifdef __cplusplus
}
#endif
