#pragma once
#include "eg_automation.h"
#include "eg_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_AUTOMATION_STORE_SCHEMA 1
#define EG_AUTOMATION_STORE_HEADER 12
#define EG_AUTOMATION_STORE_RULE 115
#define EG_AUTOMATION_STORE_MAX (EG_AUTOMATION_STORE_HEADER+EG_AUTOMATION_LIMIT*EG_AUTOMATION_STORE_RULE)

typedef struct {
    uint32_t checksum;
    uint16_t size;
    uint8_t status;
    bool checked;
    esp_err_t error;
} eg_automation_store_t;

/* Load only into an empty, disabled, unstarted owner-task manager. All
 * definitions are restored or none; no scheduling or tool invocation.
 * Invalid/unsupported/missing-tool records remain untouched in flash. */
void eg_automation_store_load(eg_automation_store_t *,eg_automation_t *,const eg_config_state_t *);
/* Explicit save only, compare-before-write, no saved runtime state.
 * Safe boot, failed load/IO, active run or external record change blocks. */
eg_config_save_result_t eg_automation_store_save(eg_automation_store_t *,const eg_automation_t *,const eg_config_state_t *);

#ifdef __cplusplus
}
#endif
