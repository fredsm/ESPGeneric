#pragma once
#include "eg_config.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_TOOL_PREFS_WIRE_SIZE 12u
typedef struct {
    uint32_t disabled_addons; /* stable add-on ID bit, including uncompiled IDs */
    uint8_t columns,rows; /* both zero = adaptive, otherwise 1..6 */
} eg_tool_prefs_t;
typedef struct {
    eg_tool_prefs_t value;
    eg_config_status_t status;
    int32_t error;
} eg_tool_prefs_state_t;
eg_tool_prefs_t eg_tool_prefs_defaults(void);
bool eg_tool_prefs_valid(eg_tool_prefs_t);
bool eg_tool_prefs_encode(eg_tool_prefs_t,uint8_t wire[EG_TOOL_PREFS_WIRE_SIZE]);
eg_config_status_t eg_tool_prefs_decode(const uint8_t wire[EG_TOOL_PREFS_WIRE_SIZE],eg_tool_prefs_t *);
void eg_tool_prefs_load(eg_tool_prefs_state_t *);
eg_config_save_result_t eg_tool_prefs_save(eg_tool_prefs_state_t *,const eg_config_state_t *,eg_tool_prefs_t);
#ifdef __cplusplus
}
#endif
