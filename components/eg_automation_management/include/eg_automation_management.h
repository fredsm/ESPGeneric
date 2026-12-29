#pragma once
#include "eg_automation.h"
#include "eg_management.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Stable local management operations. No remote automation authority. */
#define EG_MGMT_OP_AUTO_READ UINT16_C(14)
#define EG_MGMT_OP_AUTO_PUT UINT16_C(15)
#define EG_MGMT_OP_AUTO_TEXT UINT16_C(16)
#define EG_MGMT_OP_AUTO_COMMAND UINT16_C(17)
#define EG_MGMT_OP_AUTO_SAVE UINT16_C(18)
#define EG_MGMT_OP_AUTO_REFERENCE UINT16_C(19)
#define EG_AUTO_META_BYTES 64
#define EG_AUTO_TEXT_BYTES (2+EG_TOOL_TEXT_LIMIT+1)
#define EG_AUTO_COMMAND_BYTES 7
enum {EG_AUTO_READ_LIST,EG_AUTO_READ_RULE,EG_AUTO_READ_TEXT,EG_AUTO_READ_STATUS};
enum {EG_AUTO_CMD_GLOBAL,EG_AUTO_CMD_ENABLE,EG_AUTO_CMD_REMOVE,EG_AUTO_CMD_ARM,EG_AUTO_CMD_CANCEL};
/* Read request: selector, ID LE16 (zero for list).
 * Rule metadata is exactly 64 bytes, with argument types inferred from
 * the immutable selected tool schema. Text is a separate bounded field.
 * Put operations require disabled rules and never enable/execute/save. */
esp_err_t eg_automation_manage_read(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_automation_manage_put(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_automation_manage_text(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_automation_manage_command(void *,const uint8_t *,size_t,eg_management_value_t *);
/* Trusted physical console adapter; no retained session or buffers. */
bool eg_automation_console_line(char *,eg_management_t *);
#ifdef __cplusplus
}
#endif
