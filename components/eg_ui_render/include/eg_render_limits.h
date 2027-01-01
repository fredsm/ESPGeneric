#pragma once
#include "eg_ui_render.h"
#if defined(EG_LIMIT_RENDER_MAX) || defined(EG_LIMIT_REFRESH_MAX)
#include "eg_workload.h"
#endif

#ifdef EG_LIMIT_RENDER_MAX
#define EG_RENDER_MIN_BYTES EG_LIMIT_RENDER_MIN
#else
#define EG_RENDER_MIN_BYTES EG_UI_RENDER_SCRATCH
#endif

/* Sample once per step. Keep the dirty cursor across changes in packet size. */
static inline size_t eg_render_limits(uint8_t *budget)
{
    size_t bytes = EG_UI_RENDER_SCRATCH;
    unsigned packets = EG_UI_RENDER_PACKET_LIMIT;
#if defined(EG_LIMIT_RENDER_MAX) || defined(EG_LIMIT_REFRESH_MAX)
    bool pressure = eg_work_pressure();
#ifdef EG_LIMIT_RENDER_MAX
    bytes = EG_WORK_ALLOWANCE(RENDER, bytes, EG_RESOURCE_BYTES, pressure);
#endif
#ifdef EG_LIMIT_REFRESH_MAX
    packets = EG_WORK_ALLOWANCE(REFRESH, packets, EG_RESOURCE_COUNT, pressure || eg_work_saving());
#endif
#endif
    if (*budget > packets) *budget = (uint8_t)packets;
    return bytes;
}
