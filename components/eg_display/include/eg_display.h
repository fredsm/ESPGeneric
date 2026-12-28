#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Logical coordinates are independent of bus, physical panel and memory size.
 * RGB565 is little-endian, RGB888 is R/G/B, MONO1 is row-packed MSB first.
 * No framebuffer or byte swapping is performed by the manager. */
typedef enum { EG_DISPLAY_RGB565=1, EG_DISPLAY_RGB888, EG_DISPLAY_MONO1 } eg_display_format_t;
typedef struct { uint16_t width, height; uint8_t format; } eg_display_info_t;
typedef struct { uint16_t x, y, width, height; } eg_display_region_t;

/* Immutable provider and context must outlive the manager. Start/stop/write
 * are bounded synchronous owner-task calls. Provider owns verified board
 * routing and the shared resource registry, not the display manager.
 * Stop must unwind partial start and be safe to retry after failure.
 * Write must never retain the caller's pixel pointer, even on timeout;
 * provider owns any pending transfer storage and its recovery. */
typedef struct {
    esp_err_t (*start)(void *context);
    esp_err_t (*stop)(void *context);
    esp_err_t (*write)(void *context, const eg_display_region_t *region,
                       const void *pixels, size_t bytes);
    void *context;
    eg_display_info_t info;
} eg_display_provider_t;

typedef enum { EG_DISPLAY_IDLE, EG_DISPLAY_ACTIVE, EG_DISPLAY_FAULT, EG_DISPLAY_STOPPED } eg_display_state_t;
typedef struct {
    eg_display_info_t info;
    esp_err_t error, cleanup_error;
    uint8_t state;
    bool available, busy;
} eg_display_status_t;
typedef struct {
    const eg_display_provider_t *provider;
    eg_capabilities_t *caps;
    eg_event_bus_t *events;
    esp_err_t error, cleanup_error;
    uint8_t state;
    bool initialized, busy;
} eg_display_t;

/* Zeroed, caller-owned singleton, no automatic start. NULL provider is valid.
 * All mutations are owner-task only, forbidden from core event callbacks.
 * Status is a snapshot, not an admission reservation. */
esp_err_t eg_display_init(eg_display_t *m, const eg_display_provider_t *provider,
                          eg_capabilities_t *caps, eg_event_bus_t *events);
esp_err_t eg_display_start(eg_display_t *m);
/* Exact tightly packed byte count, nonempty in-bounds region. Failed
 * provider operation clears readiness and requires explicit stop/recovery. */
esp_err_t eg_display_write(eg_display_t *m, const eg_display_region_t *region,
                           const void *pixels, size_t bytes);
esp_err_t eg_display_stop(eg_display_t *m);
esp_err_t eg_display_status(const eg_display_t *m, eg_display_status_t *out);
/* Never retries a retained failed operation implicitly. */
esp_err_t eg_display_shutdown(eg_display_t *m);

#ifdef __cplusplus
}
#endif
