#pragma once
#include "eg_management.h"
#include "eg_lifecycle.h"
#include "eg_resources.h"
#include "eg_config.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_MGMT_OP_DIAGNOSTICS UINT16_C(4)
#define EG_MGMT_OP_MANAGER UINT16_C(5)
#ifdef EG_WORK_MONITOR
#define EG_MGMT_OP_RESOURCES UINT16_C(23)
esp_err_t eg_system_resource_diagnostic(void *,const uint8_t *,size_t,eg_management_value_t *);
#endif
typedef struct {
    const eg_lifecycle_t *lifecycle;
    const eg_resources_t *resources;
    const eg_event_bus_t *events;
    const eg_config_state_t *config;
} eg_system_diagnostic_sources_t;
/* Overview length 30: boot mode, manager count, claim count, config state,
 * event drops u32, config error i32, active/failed/blocked/retained masks
 * u32, event count, write eligibility. LE. Manager detail: id, state, error i32. */
esp_err_t eg_system_diagnostics(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_system_manager_diagnostic(void *,const uint8_t *,size_t,eg_management_value_t *);
#ifdef __cplusplus
}
#endif
