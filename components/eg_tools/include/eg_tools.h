#pragma once
#include <stddef.h>
#include "eg_capabilities.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_TOOL_LIMIT 64
#define EG_TOOL_NONE UINT16_C(0)

typedef enum {
    EG_TOOL_GENERAL, EG_TOOL_SYSTEM, EG_TOOL_CONNECTIVITY, EG_TOOL_STORAGE,
    EG_TOOL_SENSORS, EG_TOOL_UTILITIES, EG_TOOL_MANAGEMENT, EG_TOOL_CATEGORY_COUNT
} eg_tool_category_t;

/* IDs are stable nonzero logical identifiers, never resource owner IDs.
 * Descriptors and names are immutable and must outlive the catalog. */
typedef struct {
    const char *name;
    uint32_t required;
    uint16_t id;
    uint8_t category;
} eg_tool_descriptor_t;

typedef enum {
    EG_TOOL_UNAVAILABLE, EG_TOOL_NOT_COMPILED, EG_TOOL_UNSUPPORTED,
    EG_TOOL_NOT_CONFIGURED, EG_TOOL_MISSING_PROVIDER, EG_TOOL_INACTIVE,
    EG_TOOL_READY
} eg_tool_availability_t;

typedef struct {
    const eg_tool_descriptor_t *catalog;
    eg_capabilities_t *capabilities;
    uint8_t count;
    bool initialized;
} eg_tools_t;

/* Zero-initialize once. Single owner task. Empty catalogs are valid.
 * Validation is atomic; no driver starts, tasks, allocations or event queues.
 * Availability is live, not cached, and never grants resource ownership. */
bool eg_tools_init(eg_tools_t *manager, const eg_tool_descriptor_t *catalog,
                   size_t count, eg_capabilities_t *caps);
bool eg_tools_shutdown(eg_tools_t *manager);
size_t eg_tools_count(const eg_tools_t *manager);
const eg_tool_descriptor_t *eg_tools_at(const eg_tools_t *manager, size_t index);
const eg_tool_descriptor_t *eg_tools_find(const eg_tools_t *manager, uint16_t id);
eg_tool_availability_t eg_tools_availability(const eg_tools_t *manager, uint16_t id);

#ifdef __cplusplus
}
#endif
