#pragma once
#include "eg_addons.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {EG_REF_UPTIME=1,EG_REF_FREE_HEAP=2,EG_REF_WAIT=3};
enum {EG_REF_DIAGNOSTICS=9, EG_REF_FILES=10};
#ifdef EG_INSPECTOR
extern const eg_tool_ops_t eg_ref_view_ops;
#ifdef EG_GPS
#define EG_REF_GPS 11
#define EG_GPS_ENTRY ,{.id=EG_REF_GPS,.name="GPS",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_view_ops}
#else
#define EG_GPS_ENTRY
#endif
#define EG_REF_VAULT 12
#define EG_REF_WALLET 13
#ifdef EG_VAULT
#define EG_SAFE_ENTRY ,{.id=EG_REF_VAULT,.name="Vault",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_view_ops}
#else
#define EG_SAFE_ENTRY
#endif
#ifdef EG_WALLET
#define EG_CARD_ENTRY ,{.id=EG_REF_WALLET,.name="IDWallet",.category=EG_TOOL_UTILITIES,.ops=&eg_ref_view_ops}
#else
#define EG_CARD_ENTRY
#endif
#define EG_VIEW_ENTRIES \
    ,{.id=EG_REF_DIAGNOSTICS,.name="Diagnostics",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_view_ops}, \
    {.id=EG_REF_FILES,.name="File Manager",.category=EG_TOOL_UTILITIES,.ops=&eg_ref_view_ops} EG_GPS_ENTRY EG_SAFE_ENTRY EG_CARD_ENTRY
#define EG_DIAG_MEMBER ,EG_REF_DIAGNOSTICS
#else
#define EG_VIEW_ENTRIES
#define EG_DIAG_MEMBER
#endif
/* Common immutable entries reused by optional extended catalogs. */
extern const eg_tool_ops_t eg_ref_uptime_ops,eg_ref_heap_ops,eg_ref_wait_ops;
#define EG_REFERENCE_CATALOG_ENTRIES \
    {.id=EG_REF_UPTIME,.name="Uptime seconds",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_uptime_ops}, \
    {.id=EG_REF_FREE_HEAP,.name="Free heap bytes",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_heap_ops}, \
    {.id=EG_REF_WAIT,.name="Wait milliseconds",.category=EG_TOOL_UTILITIES,.flags=EG_TOOL_BACKGROUND,.ops=&eg_ref_wait_ops} EG_VIEW_ENTRIES
const eg_tool_descriptor_t *eg_reference_tools(size_t *count);
const eg_addon_descriptor_t *eg_reference_addons(size_t *count);
#ifdef __cplusplus
}
#endif
