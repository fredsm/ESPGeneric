#pragma once
#include "eg_addons.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {EG_REF_UPTIME=1,EG_REF_FREE_HEAP=2,EG_REF_WAIT=3};
const eg_tool_descriptor_t *eg_reference_tools(size_t *count);
const eg_addon_descriptor_t *eg_reference_addons(size_t *count);
#ifdef __cplusplus
}
#endif
