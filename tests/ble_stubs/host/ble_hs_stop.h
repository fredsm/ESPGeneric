#pragma once
struct ble_hs_stop_listener {int unused;};
int ble_hs_stop(struct ble_hs_stop_listener *l,void (*cb)(int,void*),void *arg);
