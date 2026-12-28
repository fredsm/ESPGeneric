#pragma once
#include "eg_tools.h"
#include "eg_tool_prefs.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_ADDON_LIMIT 32u
typedef struct {
    const char *name;
    const uint16_t *tools; /* stable tool IDs, exactly one add-on per member */
    uint8_t id,count; /* ID is a persistent bit position, never renumber */
} eg_addon_descriptor_t;
typedef struct {
    const eg_addon_descriptor_t *catalog;
    eg_tools_t *tools;
    eg_tool_prefs_t *prefs; /* caller-owned settings, update via set_enabled */
    uint8_t count;
    bool initialized;
} eg_addons_t;
/* Register after tool catalog init, before binding. No copies, claims, hardware
 * startup or writes. Ungrouped tools are always admitted by this policy. */
esp_err_t eg_addons_init(eg_addons_t *,eg_tools_t *,eg_tool_prefs_t *,
    const eg_addon_descriptor_t *,size_t count);
size_t eg_addons_count(const eg_addons_t *);
const eg_addon_descriptor_t *eg_addons_at(const eg_addons_t *,size_t index);
bool eg_addons_enabled(const eg_addons_t *,uint8_t id);
bool eg_addons_tool_enabled(const eg_addons_t *,uint16_t tool);
/* Refuse disable while any member is active or quarantined. Never cancel,
 * force cleanup or save implicitly. Unknown persistent bits survive edits. */
esp_err_t eg_addons_set_enabled(eg_addons_t *,uint8_t id,bool enabled);
#ifdef __cplusplus
}
#endif
