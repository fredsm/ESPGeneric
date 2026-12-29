#pragma once
#include "eg_automation.h"
/* Existing owner task only. Events must be drained by the owner before
 * stepping. One admission per step; settle the exact run before slot reuse. */
esp_err_t eg_automation_dispatch_step(eg_automation_t *,uint64_t now,uint64_t utc);
uint64_t eg_automation_dispatch_due(const eg_automation_t *);
/* Future deadlines are safe only for deadline-aware automatic light sleep.
 * The caller must include dispatch_due in the power manager wake deadline. */
bool eg_automation_dispatch_sleep_ready(const eg_automation_t *,uint64_t now);
