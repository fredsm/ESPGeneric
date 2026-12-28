#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "eg_connectivity.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_NET_LIMIT 3
#define EG_NET_NONE UINT8_MAX

typedef enum { EG_NET_DHCP, EG_NET_STATIC } eg_net_mode_t;
typedef enum { EG_NET_DOWN, EG_NET_LINK, EG_NET_IP } eg_net_state_t;

/* IPv4 values use ESP-NETIF network byte order. Zero gateway means local-only.
 * Zero DNS omits configuration of that server on the fresh native interface. */
typedef struct {
    esp_netif_ip_info_t ip;
    uint32_t dns[2];
    uint8_t mode;
} eg_net_config_t;

typedef struct {
    esp_netif_ip_info_t ip;
    uint32_t dns[2];
    esp_err_t error;
    uint32_t generation;
    uint8_t kind, state, mode;
} eg_net_status_t;

typedef struct {
    esp_netif_t *netif;
    eg_net_status_t status;
    /* Only kind/generation (immutable while attached), pending and dirty are
     * read or written by callbacks, under the manager's spinlock. */
    uint8_t pending;
    bool dirty;
} eg_net_slot_t;

typedef struct {
    eg_connectivity_t *connections;
    eg_capabilities_t *capabilities;
    eg_event_bus_t *events;
    TaskHandle_t owner;
    portMUX_TYPE lock;
    eg_net_slot_t slots[EG_NET_LIMIT];
    esp_err_t stack_error;
    uint8_t preferred, native_default;
    bool initialized, running, started, attempted, busy;
} eg_network_t;

/* Zero-init once; owner must stay alive until every adapter has quiesced.
 * All APIs except signal are owner-task only; no ISR APIs. No physical
 * providers are registered by this component. */
esp_err_t eg_net_init(eg_network_t *m, eg_connectivity_t *connections,
                      eg_capabilities_t *caps, eg_event_bus_t *events);
/* Explicit one-shot ESP-NETIF + default event loop initialization.
 * SDK stack cannot be deinitialized in IDF 5.5.2; retained until reboot. */
esp_err_t eg_net_start(eg_network_t *m);
/* Higher native route priority wins. Fixed before attaching/up; AP local only. */
int eg_net_priority(unsigned kind);
/* Adapter owns a freshly created, DOWN native interface and its event handlers.
 * Call in the matching connection generation's start callback, before native
 * start. On any failure caller must destroy that fresh interface during
 * rollback. No attach-time hardware activation or dynamic allocation here. */
esp_err_t eg_net_attach(eg_network_t *m, unsigned kind, uint32_t generation,
                        esp_netif_t *netif, const eg_net_config_t *config);
/* Call at the beginning of a matching STOPPING callback, before any native
 * teardown can fail. Withdraw cached IP/route/readiness without releasing the
 * registered handle; callbacks from a retained generation cannot restore it. */
esp_err_t eg_net_quiesce(eg_network_t *m, unsigned kind, uint32_t generation);
/* Adapter must stop native interface and quiesce/unregister callbacks first,
 * then detach, then destroy handle. Failed detach retains registration. */
esp_err_t eg_net_detach(eg_network_t *m, unsigned kind, uint32_t generation);
/* SDK callback bridge: latest complete state hint, after native event actions.
 * DOWN clears lease eligibility; LINK is link-up/no lease (including IP lost);
 * IP indicates link-up/valid DHCP lease, or static link up. Tokens prevent
 * stale callbacks from recycled connections. No pointer data retained.
 * Thread-safe in task context only. No SDK/core event operations here. */
bool eg_net_signal(eg_network_t *m, unsigned kind, uint32_t generation, eg_net_state_t state);
/* Owner waits on its reserved task notification (index zero), processes at
 * most one coalesced sample per slot, and dispatches existing core events.
 * No waiting if there are no interfaces. A future driver/runtime must pump
 * while active; never use a blocking console loop while owning live netifs. */
esp_err_t eg_net_pump(eg_network_t *m, TickType_t wait_ticks);
esp_err_t eg_net_status(const eg_network_t *m, unsigned kind, eg_net_status_t *out);
/* Preferred usable uplink and observed SDK default are separate, NONE if
 * absent/unusable. No forced default override or internet reachability claim. */
esp_err_t eg_net_route(const eg_network_t *m, uint8_t *preferred, uint8_t *native_default);
esp_err_t eg_net_shutdown(eg_network_t *m);

/* Owner-task only, pure conservative sleep admission; never stops a service. */
bool eg_net_sleep_quiescent(eg_network_t *m);

#ifdef __cplusplus
}
#endif
