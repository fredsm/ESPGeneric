#pragma once
#include "eg_touch.h"
#include "eg_board.h"
#ifdef __cplusplus
extern "C" {
#endif
bool eg_touch_transform_valid(const eg_board_touch_t *t);
esp_err_t eg_touch_transform(const eg_board_touch_t *t, uint16_t x, uint16_t y,
                             bool clamp, eg_touch_sample_t *out);
#ifdef __cplusplus
}
#endif
