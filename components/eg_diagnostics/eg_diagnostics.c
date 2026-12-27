#include "eg_diagnostics.h"
#include <inttypes.h>
#include "esp_log.h"
#include "esp_system.h"
#include "eg_board.h"

void eg_diagnostics_report(void)
{
    ESP_LOGI("eg_diag", "Reset reason: %d", (int)esp_reset_reason());
    if (!eg_board_info()->routing_verified) return;
    size_t interface_count, device_count;
    const eg_board_interface_t *interfaces = eg_board_interfaces(&interface_count);
    const eg_board_device_t *devices = eg_board_devices(&device_count);
    ESP_LOGI("eg_diag", "Declared bindings: %u interfaces, %u devices (not probed)",
             (unsigned)interface_count, (unsigned)device_count);
    for (size_t n = 0; n < interface_count; ++n) {
        const eg_board_interface_t *i = &interfaces[n];
        ESP_LOGI("eg_diag", "Interface %s: kind=%u controller=%u rate=%" PRIu32,
                 i->id, (unsigned)i->kind, (unsigned)i->instance, i->rate);
    }
    for (size_t n = 0; n < device_count; ++n) {
        const eg_board_device_t *d = &devices[n];
        ESP_LOGI("eg_diag", "Device %s: kind=%u driver=%s",
                 d->id, (unsigned)d->kind, d->driver);
    }
}
