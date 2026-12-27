#pragma once
#include "eg_board.h"
#include "eg_resources.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Synchronous, single-owner-task callbacks. Start may fail after partial
 * hardware initialization. Stop is mandatory and must handle that case.
 * Callbacks may use the attached bus transaction API; no driver lifecycle
 * re-entry or direct manipulation of registry claims/handles is allowed. */
typedef struct {
    esp_err_t (*start)(void *context);
    esp_err_t (*stop)(void *context);
} eg_driver_ops_t;

typedef enum {
    EG_DRIVER_IDLE, EG_DRIVER_STARTING, EG_DRIVER_ACTIVE, EG_DRIVER_STOPPING,
    EG_DRIVER_STOPPED, EG_DRIVER_FAILED, EG_DRIVER_CLEANUP_FAILED
} eg_driver_state_t;

/* Caller-owned, initially zeroed. Do not copy/move/reinitialize live handles.
 * Ops, context, resources and parent bus must outlive the binding.
 * Error records the start/stop error; cleanup_error records failed unwind.
 * A cleanup failure permanently quarantines this handle and its claims;
 * an attached client's failed cleanup also blocks new use of its bus.
 * No tasks, heap, global registry or generic SDK driver installation. */
typedef struct eg_driver {
    const eg_driver_ops_t *ops;
    void *context;
    eg_resources_t *resources;
    const eg_board_interface_t *interface;
    const eg_board_device_t *device;
    struct eg_driver *bus;
    uint32_t clients;
    esp_err_t error, cleanup_error;
    uint8_t owner, state, device_index, transaction;
    bool quarantined; /* parent bus blocked after an uncertain client cleanup */
} eg_driver_t;

/* I2C/SPI bus manager: exclusively claims the controller and common pins.
 * Only real, verified board bindings are accepted. */
esp_err_t eg_driver_start_bus(eg_driver_t *driver, eg_resources_t *resources,
                             uint8_t owner, const char *interface_id,
                             const eg_driver_ops_t *ops, void *context);

/* GPIO and UART devices are exclusive (bus must be NULL). I2C/SPI devices
 * attach to the matching active bus; SPI claims CS, I2C has no private pin.
 * driver_id must match the board's declared driver; compilation/activation
 * policy belongs to the caller's selected module and manager. */
esp_err_t eg_driver_start_device(eg_driver_t *driver, eg_resources_t *resources,
                                uint8_t owner, const char *device_id, const char *driver_id,
                                eg_driver_t *bus, const eg_driver_ops_t *ops, void *context);

/* Stop hardware before releasing exactly this binding's claims. An active
 * bus cannot stop while any client (including failed-cleanup clients) remains.
 * A stopped/failed-cleanly handle may be explicitly restarted. A cleanup-
 * failed handle returns its saved cleanup error without invoking stop again.
 * Missing/reassigned claims or an abandoned callback transaction suppress
 * unsafe cleanup callbacks. Manual registry mutation remains prohibited. */
esp_err_t eg_driver_stop(eg_driver_t *driver);

/* Nonblocking logical transaction guard; no scheduling or SDK bus transfer.
 * Only an attached client may begin/end, including its init/cleanup callback.
 * Bus SDK access must occur through the owning bus implementation while held.
 * Finish synchronously before returning unless a transport explicitly retains
 * persistent storage and the guard for an outstanding native transfer, and
 * exposes a bounded completion-drain operation. Nesting is rejected. Driver
 * lifecycle callbacks must still finish their transactions before returning. */
bool eg_driver_bus_begin(eg_driver_t *client);
bool eg_driver_bus_end(eg_driver_t *client);

#ifdef __cplusplus
}
#endif
