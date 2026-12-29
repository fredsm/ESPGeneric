#pragma once
#include "eg_management.h"
#include "eg_tools.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_MGMT_OP_TOOL_CATALOG UINT16_C(10)
#define EG_MGMT_OP_TOOL_RUN UINT16_C(11)
#define EG_MGMT_TOOL_CATALOG_MAX 7
#define EG_MGMT_TOOL_RUN_BYTES 20
/* Context is the existing tool runtime. Only exact reviewed reference
 * descriptors are admitted. No arguments, async runs, or new ownership. */
esp_err_t eg_management_tool_catalog(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_management_tool_run(void *,const uint8_t *,size_t,eg_management_value_t *);
#ifdef __cplusplus
}
#endif
