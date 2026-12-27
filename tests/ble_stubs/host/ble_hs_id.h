#pragma once
#include "host/ble_hs.h"
int ble_hs_id_gen_rnd(int nrpa,ble_addr_t *addr);
int ble_hs_id_set_rnd(const uint8_t *addr);
