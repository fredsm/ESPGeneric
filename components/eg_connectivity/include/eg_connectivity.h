#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "eg_capabilities.h"
#include "eg_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Logical connections, not physical radios or native interface indices.
 * STA/AP may share one native radio. One descriptor per logical kind. */
enum { EG_CONN_STA, EG_CONN_AP, EG_CONN_BLE, EG_CONN_ETHERNET, EG_CONN_USB,
       EG_CONN_KIND_COUNT };
#define EG_CONN_BIT(kind) ((uint8_t)(1u << (kind)))
#define EG_CONN_MASK ((uint8_t)((1u << EG_CONN_KIND_COUNT) - 1u))
#define EG_CONN_PROVIDER_LIMIT 4
#define EG_CONN_OWNER_LIMIT 24

typedef enum { EG_CONN_OFF, EG_CONN_AUTO, EG_CONN_ON } eg_conn_mode_t;
typedef enum { EG_CONN_IDLE, EG_CONN_STARTING, EG_CONN_CONNECTING, EG_CONN_LINK_UP,
               EG_CONN_READY, EG_CONN_STOPPING, EG_CONN_FAILED,
               EG_CONN_QUARANTINED } eg_conn_state_t;

/* Both directions of each pair must agree; self/unknown bits are invalid.
 * Priority 0 is highest. Priorities are advisory, never implicit preemption.
 * Runtime policy is volatile, default permissive, all modes initially OFF. */
typedef struct {
    uint8_t coexist[EG_CONN_KIND_COUNT];
    uint8_t priority[EG_CONN_KIND_COUNT];
} eg_conn_policy_t;

typedef struct {
    /* Pure, optional aggregate admission check. No native changes, callbacks
     * or blocking; called for each provider in the proposed occupied set. */
    bool (*admit)(void *context, uint8_t proposed);
    /* Start accepts a generation, not a readiness guarantee. Failed start
     * must be safe to stop. Stop confirms complete quiescence/claim release
     * (including callback unregistration), or reports uncertain cleanup. */
    esp_err_t (*start)(void *context, uint32_t generation);
    esp_err_t (*stop)(void *context);
    /* Optional synchronous lease revocation, before another request can reuse the owner ID. */
    esp_err_t (*release)(void *context, unsigned owner);
} eg_conn_ops_t;

typedef struct {
    const eg_conn_ops_t *ops;
    void *context;
    uint8_t kind;
    uint8_t coexist; /* immutable provider hardware compatibility */
} eg_conn_provider_t;

typedef struct {
    uint32_t generation;
    esp_err_t error, cleanup_error;
    uint32_t owners;
    uint8_t mode, state;
} eg_conn_status_t;

/* Read-only snapshot, available even for uncompiled or ineligible slots.
 * Pairwise mask is not a guarantee of aggregate admission. */
typedef struct {
    eg_conn_status_t status;
    uint8_t policy, hardware, pairwise, priority;
    bool board, compiled, occupied, ready, running;
} eg_conn_diag_t;

typedef struct {
    const eg_conn_provider_t *providers;
    eg_capabilities_t *capabilities;
    eg_event_bus_t *events;
    eg_conn_status_t slots[EG_CONN_KIND_COUNT];
    eg_conn_policy_t policy;
    uint32_t sequence;
    uint8_t board, compiled, occupied, ready, count;
    bool initialized, running, busy;
} eg_connectivity_t;

/* Zero-initialize context once. Single owner task only; no SDK callback/ISR
 * calls. All descriptors and contexts outlive the manager. Board eligibility
 * is independently declared, never inferred from provider registration.
 * The existing native radio board flags are sufficient only for native STA,
 * AP and BLE; external bindings must be verified by future adapters. */
uint8_t eg_conn_native_board_mask(uint32_t board_caps);
eg_conn_policy_t eg_conn_default_policy(void);
esp_err_t eg_conn_init(eg_connectivity_t *manager, const eg_conn_provider_t *providers,
                       size_t count, uint8_t board, eg_capabilities_t *caps,
                       eg_event_bus_t *events);
esp_err_t eg_conn_set_policy(eg_connectivity_t *manager, const eg_conn_policy_t *policy);
esp_err_t eg_conn_set_mode(eg_connectivity_t *manager, unsigned kind, eg_conn_mode_t mode);
esp_err_t eg_conn_request(eg_connectivity_t *manager, unsigned kind, unsigned owner);
esp_err_t eg_conn_release(eg_connectivity_t *manager, unsigned kind, unsigned owner);
esp_err_t eg_conn_status(const eg_connectivity_t *manager, unsigned kind, eg_conn_status_t *out);
esp_err_t eg_conn_diagnostic(const eg_connectivity_t *manager, unsigned kind, eg_conn_diag_t *out);
/* Owner-task delivery only, after start returns; stale generations rejected.
 * READY means provider-specific usable service, not internet reachability.
 * FAILED requires a nonzero error; other reports require ESP_OK. */
esp_err_t eg_conn_report(eg_connectivity_t *manager, unsigned kind, uint32_t generation,
                         eg_conn_state_t state, esp_err_t error);
esp_err_t eg_conn_shutdown(eg_connectivity_t *manager);

/* Owner-task only, pure conservative sleep admission; never stops a service. */
bool eg_conn_sleep_quiescent(const eg_connectivity_t *m);

#ifdef __cplusplus
}
#endif
