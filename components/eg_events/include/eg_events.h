#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EG_EVENT_CAPACITY 8
#define EG_EVENT_SUBSCRIBERS 4
#define EG_EVENT_ANY 0

enum { EG_EVENT_MANAGER_STATE = 1, EG_EVENT_BOOT_COMPLETE, EG_EVENT_STORAGE_VOLUME, EG_EVENT_CONNECTION_STATE, EG_EVENT_NETWORK_INTERFACE, EG_EVENT_POWER_POLICY };
typedef struct {
    uint16_t type;
    uint8_t source;
    uint8_t detail;
    int32_t value;
} eg_event_t;
typedef void (*eg_event_handler_t)(const eg_event_t *, void *);
typedef struct {
    eg_event_handler_t handler;
    void *context;
    uint16_t filter;
} eg_event_subscription_t;

/* Single owner task; not thread-safe or ISR-safe. Callbacks may post,
 * but must not change subscriptions or recursively dispatch. */
typedef struct {
    eg_event_t queue[EG_EVENT_CAPACITY];
    eg_event_subscription_t subscribers[EG_EVENT_SUBSCRIBERS];
    uint32_t dropped;
    uint8_t head, count;
    bool dispatching;
#ifdef EG_CPU_SLICE_US
    uint8_t batch, high_water;
    uint32_t time_yields;
#endif
} eg_event_bus_t;

void eg_events_init(eg_event_bus_t *bus);
bool eg_events_subscribe(eg_event_bus_t *bus, uint16_t filter,
                         eg_event_handler_t handler, void *context);
bool eg_events_unsubscribe(eg_event_bus_t *bus, uint16_t filter,
                           eg_event_handler_t handler, void *context);
bool eg_events_post(eg_event_bus_t *bus, eg_event_t event);
unsigned eg_events_dispatch(eg_event_bus_t *bus, unsigned budget);

#ifdef __cplusplus
}
#endif
