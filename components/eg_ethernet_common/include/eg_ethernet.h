#pragma once
#include "eg_network.h"
#include "eg_resources.h"
#include "eg_board.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Metadata-only registration; generic builds may register but cannot activate without a binding.
 * One selected provider, one exclusive physical interface, DHCP by default.
 * Pump the existing network owner while leased; no separate application task. */
const eg_conn_provider_t *eg_eth_native_provider(eg_network_t *, eg_resources_t *, uint8_t owner);
const eg_conn_provider_t *eg_eth_spi_provider(eg_network_t *, eg_resources_t *, uint8_t owner);
#ifdef __cplusplus
}
#endif
