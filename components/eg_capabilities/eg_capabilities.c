#include "eg_capabilities.h"

_Static_assert(sizeof(eg_capabilities_t) == 16, "capability registry must remain compact");

bool eg_capabilities_init(eg_capabilities_t *caps, uint32_t silicon,
                          uint32_t board, uint32_t compiled)
{
    *caps = (eg_capabilities_t){0};
    if ((silicon & ~EG_CAP_HARDWARE_MASK) || (board & ~silicon) ||
        (compiled & ~(silicon | EG_CAP_SOFTWARE_MASK)) ||
        ((compiled & EG_CAP_DIAGNOSTIC_LOOPBACK) && !(compiled & EG_CAP_DIAGNOSTICS))) return false;
    *caps = (eg_capabilities_t){silicon, board, compiled, 0};
    return true;
}

bool eg_capabilities_set_ready(eg_capabilities_t *caps, uint32_t mask, bool ready)
{
    if (!mask || (mask & ~EG_CAP_KNOWN_MASK)) return false;
    if (ready) {
        const uint32_t eligible = caps->compiled & (caps->board | EG_CAP_SOFTWARE_MASK);
        if (mask & ~eligible) return false;
        /* Loopback depends on the diagnostics service. */
        if ((mask & EG_CAP_DIAGNOSTIC_LOOPBACK) &&
            !((caps->ready | mask) & EG_CAP_DIAGNOSTICS)) return false;
        caps->ready |= mask;
    } else {
        if (mask & EG_CAP_DIAGNOSTICS) mask |= EG_CAP_DIAGNOSTIC_LOOPBACK;
        caps->ready &= ~mask;
    }
    return true;
}
