#pragma once
#include "eg_power.h"
#include "eg_peripherals.h"
/* Pure peer admission. No power lock, standby callback, task or SDK call.
 * Every active/pending/quarantined session must close explicitly. */
uint16_t eg_peripheral_power_blockers(const eg_peripherals_t *m);
