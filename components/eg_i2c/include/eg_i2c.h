#pragma once
#include "eg_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_I2C_MAX_TRANSFER 256u /* combined write + read bytes */
#define EG_I2C_MAX_TIMEOUT_MS 1000u

/* Caller-owned, initially zeroed. Never copy/move live objects; keep the bus
 * and registry alive until all devices are closed. Native SDK handles are
 * opaque implementation state; do not manipulate them or access SDK I2C
 * directly. All operations belong to the single resource-owner task. */
typedef struct { eg_driver_t driver; void *native; } eg_i2c_bus_t;
typedef struct { eg_driver_t driver; void *native; } eg_i2c_device_t;

/* Open a verified v2 board I2C interface at the declared rate (ordinary HP
 * controller). External pull-ups are required. No automatic scan or probe.
 * SDK bus installation allocates native state only on explicit open. */
esp_err_t eg_i2c_bus_open(eg_i2c_bus_t *bus, eg_resources_t *resources,
                          uint8_t owner, const char *interface_id);
esp_err_t eg_i2c_bus_close(eg_i2c_bus_t *bus);

/* Attach a declared 7-bit device to its exact active parent bus. The
 * expected driver ID must match its board binding; use "i2c" for ordinary
 * raw transport devices, or a selected peripheral driver's own ID.
 * Device registration itself sends no data. */
esp_err_t eg_i2c_device_open(eg_i2c_device_t *device, eg_i2c_bus_t *bus,
                             uint8_t owner, const char *device_id, const char *driver_id);
esp_err_t eg_i2c_device_close(eg_i2c_device_t *device);

/* Synchronous, caller-owned buffers, no copying or queues. Nonempty transfers
 * up to EG_I2C_MAX_TRANSFER total bytes; 1..EG_I2C_MAX_TIMEOUT_MS native
 * wait timeout in ms (not a strict wall-clock deadline). Write/read uses a
 * repeated start. Return native errors; read buffers may be partial on error.
 * No automatic retry. The logical transaction guard is released on return. */
esp_err_t eg_i2c_write(eg_i2c_device_t *device, const uint8_t *data,
                       size_t size, unsigned timeout_ms);
esp_err_t eg_i2c_read(eg_i2c_device_t *device, uint8_t *data,
                      size_t size, unsigned timeout_ms);
esp_err_t eg_i2c_write_read(eg_i2c_device_t *device, const uint8_t *write_data,
                            size_t write_size, uint8_t *read_data, size_t read_size,
                            unsigned timeout_ms);

#ifdef __cplusplus
}
#endif
