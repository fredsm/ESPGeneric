#pragma once
#include "eg_input.h"
#include "eg_touch.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_input_t *input;
    eg_touch_t *touch;
    eg_input_event_t pending;
    uint32_t held_ms,last_ms;
    uint16_t start_x,start_y,x,y,excursion;
    uint8_t gesture;
    bool initialized,contact,clock_valid,ambiguous;
} eg_gestures_t;
/* Owns touch polling while in use, not the touch provider lifecycle.
 * No task, timer, heap or extra queue. Only one primary contact. */
esp_err_t eg_gestures_init(eg_gestures_t *m,eg_input_t *input,eg_touch_t *touch);
esp_err_t eg_gestures_poll(eg_gestures_t *m,uint32_t now_ms);
/* Deliver CANCEL (never UP/gesture) on an abandoned contact. Retry if full.
 * Successful cancellation resets the sampling epoch, including long standby. */
esp_err_t eg_gestures_cancel(eg_gestures_t *m);
/* Entire input service shutdown only; discards pending contact. */
esp_err_t eg_gestures_shutdown(eg_gestures_t *m);
#ifdef __cplusplus
}
#endif
