#pragma once
#include "eg_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One caller-owned zero-initialized handle per opened logical GPIO device.
 * No raw-pin API, runtime direction change, polling, interrupt or debounce.
 * Use only from the resource registry's single owner task; do not copy a
 * live handle. The base driver state/errors are available for diagnostics. */
typedef struct { eg_driver_t driver; } eg_gpio_t;

/* Device must be a verified v2 GPIO binding whose driver ID is "gpio".
 * The board's initial level is physical (0/1); no output is enabled before
 * that level is loaded. Selection alone never opens a device. */
esp_err_t eg_gpio_open(eg_gpio_t *gpio, eg_resources_t *resources,
                       uint8_t owner, const char *device_id);

/* Close disables input/output, internal pulls and interrupts. Successful
 * close releases only this pin. Failure retains ownership; no implicit retry. */
esp_err_t eg_gpio_close(eg_gpio_t *gpio);

/* Logical active/inactive values obey board active_low polarity. Input-only
 * read and output-only write; reject stale/unowned handles before SDK access.
 * Read leaves *active unchanged on error. No output-latch readback is implied. */
esp_err_t eg_gpio_read(const eg_gpio_t *gpio, bool *active);
esp_err_t eg_gpio_write(eg_gpio_t *gpio, bool active);

#ifdef __cplusplus
}
#endif
