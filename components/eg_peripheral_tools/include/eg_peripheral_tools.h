#pragma once
#include "eg_reference_tools.h"
#include "eg_peripheral_diagnostics.h"
enum {
    EG_REF_PERIPHERAL_STATUS=4,EG_REF_SENSOR_READING=5,EG_REF_GPIO_CONTROL=6,
    EG_REF_ANALOG_MONITOR=7,EG_REF_GNSS_STATUS=8
};
/* Bind once to the boot-owned manager/resources. No hardware open.
 * Only one foreground operation, no automatic launches or background work. */
esp_err_t eg_peripheral_tools_bind(eg_peripherals_t *m,eg_resources_t *resources);
const eg_tool_descriptor_t *eg_peripheral_tools_catalog(size_t *count);
const eg_addon_descriptor_t *eg_peripheral_tools_addons(size_t *count);
