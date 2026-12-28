#pragma once
#include "eg_input.h"
#include "eg_gpio.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    eg_input_t *input;
    eg_resources_t *resources;
    const eg_board_encoder_t *binding;
    eg_gpio_t phases[2];
    uint8_t owner, attempted, last;
    int8_t quarter_steps, pending;
    bool initialized, active;
} eg_rotary_t;
/* Explicit owner-task sampling; must observe each Gray-code transition.
 * A two-bit jump discards the partial detent. No IRQ, acceleration, timer. */
esp_err_t eg_rotary_init(eg_rotary_t *m,eg_input_t *input,eg_resources_t *r,uint8_t owner);
esp_err_t eg_rotary_start(eg_rotary_t *m);
esp_err_t eg_rotary_poll(eg_rotary_t *m);
esp_err_t eg_rotary_stop(eg_rotary_t *m);
/* Entire input service teardown only, discards undelivered rotation. */
esp_err_t eg_rotary_shutdown(eg_rotary_t *m);
#ifdef __cplusplus
}
#endif
