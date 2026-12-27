#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *id;
    const char *variant;
    const char *target;
    const char *psram_mode;
    uint64_t reserved_gpio_mask;
    uint64_t assignable_gpio_mask;
    uint8_t configured_flash_mb;
    uint8_t configured_psram_mb;
    bool routing_verified;
    bool native_radio;
} eg_board_info_t;

// Immutable, generated metadata; sizes are configuration, not measurements.
const eg_board_info_t *eg_board_info(void);
// Generic reference hook validates metadata only; it touches no GPIO or radio.
esp_err_t eg_board_init(void);
// Deny arbitrary pin assignment until routing and board reservations are verified.
bool eg_board_gpio_assignable(unsigned gpio);

#ifdef __cplusplus
}
#endif
