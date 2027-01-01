#pragma once
/* Provider targets are evaluated in the native unit at the point of use. */
#include <stdint.h>
#include "eg_resource_budget.h"

static inline uint64_t eg_work_target(uint64_t base, uint64_t lo, uint64_t hi, unsigned pct,
                                      eg_resource_class_t unit)
{
    eg_resource_bounds_t bounds;
    eg_budget_rule_t rule = {.minimum=lo, .maximum=hi, .preferred_percent=(uint8_t)pct};
    return eg_budget_bounds(&rule, unit, base, 0, 1, &bounds) == EG_GRANT_OK ? bounds.target : 0;
}
#define EG_WORK_TARGET(key,base,unit) eg_work_target((base),EG_LIMIT_##key##_MIN, \
    EG_LIMIT_##key##_MAX,EG_LIMIT_##key##_PCT,(unit))

#include "eg_pressure.h"

#define EG_WORK_ALLOWANCE(key,base,unit,pressure) \
    ((pressure) ? EG_LIMIT_##key##_MIN : EG_WORK_TARGET(key,base,unit))

#ifdef EG_CPU_SLICE_US
#include "esp_timer.h"
static inline bool eg_slice_expired(int64_t start)
{
    const int64_t now = esp_timer_get_time();
    return now < start || now - start >= EG_CPU_SLICE_US;
}
#endif
