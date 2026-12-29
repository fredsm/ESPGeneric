#include "eg_peripheral_power.h"
uint16_t eg_peripheral_power_blockers(const eg_peripherals_t *m)
{
    if(!m||!m->initialized||!m->caps||!(m->caps->ready&EG_CAP_PERIPHERALS))return EG_POWER_BLOCK_READY;
    return eg_peripherals_quiescent(m)?0:EG_POWER_BLOCK_RESOURCES;
}
