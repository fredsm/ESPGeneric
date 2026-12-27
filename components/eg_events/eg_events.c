#include "eg_events.h"
#include <stddef.h>

_Static_assert(sizeof(eg_event_t) == 8, "event must stay compact");

void eg_events_init(eg_event_bus_t *bus)
{
    *bus = (eg_event_bus_t){0};
}

bool eg_events_subscribe(eg_event_bus_t *bus, uint16_t filter,
                         eg_event_handler_t handler, void *context)
{
    if (!handler || bus->dispatching) return false;
    eg_event_subscription_t *slot = NULL;
    for (unsigned i = 0; i < EG_EVENT_SUBSCRIBERS; ++i) {
        eg_event_subscription_t *s = &bus->subscribers[i];
        if (s->handler == handler && s->context == context && s->filter == filter)
            return false;
        if (!s->handler && !slot) slot = s;
    }
    if (!slot) return false;
    *slot = (eg_event_subscription_t){handler, context, filter};
    return true;
}

bool eg_events_unsubscribe(eg_event_bus_t *bus, uint16_t filter,
                           eg_event_handler_t handler, void *context)
{
    if (!handler || bus->dispatching) return false;
    for (unsigned i = 0; i < EG_EVENT_SUBSCRIBERS; ++i) {
        eg_event_subscription_t *s = &bus->subscribers[i];
        if (s->handler == handler && s->context == context && s->filter == filter) {
            *s = (eg_event_subscription_t){0};
            return true;
        }
    }
    return false;
}

bool eg_events_post(eg_event_bus_t *bus, eg_event_t event)
{
    if (event.type == EG_EVENT_ANY) return false;
    if (bus->count == EG_EVENT_CAPACITY) {
        if (bus->dropped != UINT32_MAX) ++bus->dropped;
        return false;
    }
    bus->queue[(bus->head + bus->count) % EG_EVENT_CAPACITY] = event;
    ++bus->count;
    return true;
}

unsigned eg_events_dispatch(eg_event_bus_t *bus, unsigned budget)
{
    if (bus->dispatching) return 0;
    bus->dispatching = true;
    unsigned n = 0;
    while (bus->count && n < budget) {
        const eg_event_t event = bus->queue[bus->head];
        bus->head = (bus->head + 1) % EG_EVENT_CAPACITY;
        --bus->count;
        ++n;
        for (unsigned i = 0; i < EG_EVENT_SUBSCRIBERS; ++i) {
            const eg_event_subscription_t *s = &bus->subscribers[i];
            if (s->handler && (s->filter == EG_EVENT_ANY || s->filter == event.type))
                s->handler(&event, s->context);
        }
    }
    bus->dispatching = false;
    return n;
}
