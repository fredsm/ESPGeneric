#pragma once
#include "eg_input.h"
#include "eg_gpio.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    eg_gpio_t gpio;
    uint32_t changed, pressed_at;
    uint8_t pending;
    bool raw, pressed, held;
} eg_button_state_t;
typedef struct {
    eg_input_t *input;
    eg_resources_t *resources;
    const eg_board_button_t *bindings;
    eg_button_state_t keys[EG_BOARD_BUTTON_LIMIT];
    uint32_t last_ms;
    uint8_t count, owner, attempted;
    bool initialized, active, clock_valid;
} eg_buttons_t;
/* Caller-owned zeroed context; no hardware at init. Explicit start/poll/stop.
 * Poll timestamp is monotonic modulo uint32_t milliseconds, with less than
 * 2^31 ms between calls. Held-at-start is debounced as a normal press.
 * On backpressure do not resample until the pending event is accepted. */
esp_err_t eg_buttons_init(eg_buttons_t *m,eg_input_t *input,eg_resources_t *r,uint8_t owner);
esp_err_t eg_buttons_start(eg_buttons_t *m);
esp_err_t eg_buttons_poll(eg_buttons_t *m,uint32_t now_ms);
/* Stop delivers pending edges and releases before closing. Retry if full.
 * Shutdown is ONLY for entire input service teardown: discard pending
 * state because the input queue will be discarded by the caller. */
esp_err_t eg_buttons_stop(eg_buttons_t *m);
esp_err_t eg_buttons_shutdown(eg_buttons_t *m);
#ifdef __cplusplus
}
#endif
