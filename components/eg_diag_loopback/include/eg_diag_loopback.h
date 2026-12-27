#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Software-only test driver: no physical bus, allocation or persistent state.
uint32_t eg_diag_loopback_exchange(uint32_t value);
#ifdef __cplusplus
}
#endif
