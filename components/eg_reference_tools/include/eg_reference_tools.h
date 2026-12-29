#pragma once
#include "eg_addons.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {EG_REF_UPTIME=1,EG_REF_FREE_HEAP=2,EG_REF_WAIT=3};
/* Common immutable entries reused by optional extended catalogs. */
extern const eg_tool_ops_t eg_ref_uptime_ops,eg_ref_heap_ops,eg_ref_wait_ops;
#define EG_REFERENCE_CATALOG_ENTRIES \
    {.id=EG_REF_UPTIME,.name="Uptime seconds",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_uptime_ops}, \
    {.id=EG_REF_FREE_HEAP,.name="Free heap bytes",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_heap_ops}, \
    {.id=EG_REF_WAIT,.name="Wait milliseconds",.category=EG_TOOL_UTILITIES,.flags=EG_TOOL_BACKGROUND,.ops=&eg_ref_wait_ops}
const eg_tool_descriptor_t *eg_reference_tools(size_t *count);
const eg_addon_descriptor_t *eg_reference_addons(size_t *count);
#ifdef __cplusplus
}
#endif
