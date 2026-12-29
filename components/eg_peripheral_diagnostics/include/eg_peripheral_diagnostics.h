#pragma once
#include "eg_peripherals.h"
/* Pure snapshots of manager state, never discovery or hardware sampling.
 * IDs/driver pointers refer to immutable board records. */
typedef struct {
    uint32_t active_mask,quarantined_mask;
    uint8_t configured,providers,idle,active,quarantined,missing,unsupported,unavailable;
    bool ready,quiescent;
} eg_peripheral_diag_t;
typedef struct {
    const eg_board_device_t *device;
    uint32_t measurements;
    uint8_t availability;
} eg_peripheral_device_diag_t;
esp_err_t eg_peripheral_diagnostics(const eg_peripherals_t *m,eg_peripheral_diag_t *out);
esp_err_t eg_peripheral_device_diagnostics(const eg_peripherals_t *m,const char *id,eg_peripheral_device_diag_t *out);
