#pragma once
#include "eg_addons.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Optional serial adapter; borrowed line, no modification or extra RX buffer.
 * Grid changes apply on next UI boot; add-on toggles apply immediately in RAM. */
bool eg_addon_console_line(const char *,eg_addons_t *,eg_tool_prefs_state_t *,const eg_config_state_t *);
#ifdef __cplusplus
}
#endif
