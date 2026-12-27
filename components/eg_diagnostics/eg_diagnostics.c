#include "eg_diagnostics.h"
#include "esp_log.h"
#include "esp_system.h"

void eg_diagnostics_report(void)
{
    ESP_LOGI("eg_diag", "Reset reason: %d", (int)esp_reset_reason());
}
