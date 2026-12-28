#pragma once
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One primary contact in logical panel coordinates. A released contact has
 * x=y=0; multi-touch and controller-specific data are not retained. */
typedef struct { uint16_t x, y; bool pressed; } eg_touch_sample_t;
typedef struct {
    esp_err_t (*start)(void *context);
    esp_err_t (*stop)(void *context);
    esp_err_t (*read)(void *context, eg_touch_sample_t *sample);
    void *context;
    uint16_t width, height;
} eg_touch_provider_t;
typedef enum { EG_TOUCH_IDLE, EG_TOUCH_ACTIVE, EG_TOUCH_FAULT, EG_TOUCH_STOPPED } eg_touch_state_t;
typedef struct {
    eg_touch_sample_t sample;
    esp_err_t error, cleanup_error;
    uint16_t width, height;
    uint8_t state;
    bool available, valid, busy;
} eg_touch_status_t;
typedef struct {
    const eg_touch_provider_t *provider;
    eg_capabilities_t *caps;
    eg_event_bus_t *events;
    eg_touch_sample_t sample;
    esp_err_t error, cleanup_error;
    uint8_t state;
    bool initialized, busy, valid;
} eg_touch_t;

/* Same ownership contract as Display Manager: a zeroed singleton and an
 * immutable optional provider; explicit start/poll/stop. Providers normalize
 * raw coordinates and own verified routing, resources and recovery. Read
 * must be bounded. A failed/invalid read invalidates the latest snapshot and
 * quarantines the provider until explicit stop. No queue or polling task. */
esp_err_t eg_touch_init(eg_touch_t *m, const eg_touch_provider_t *provider,
                        eg_capabilities_t *caps, eg_event_bus_t *events);
esp_err_t eg_touch_start(eg_touch_t *m);
esp_err_t eg_touch_poll(eg_touch_t *m);
esp_err_t eg_touch_status(const eg_touch_t *m, eg_touch_status_t *out);
esp_err_t eg_touch_stop(eg_touch_t *m);
esp_err_t eg_touch_shutdown(eg_touch_t *m);

#ifdef __cplusplus
}
#endif
