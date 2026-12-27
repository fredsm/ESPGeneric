#include <inttypes.h>
#include "esp_log.h"
#include "esp_system.h"
#include "sdkconfig.h"

static const char *const TAG = "espgeneric";

void app_main(void)
{
    ESP_LOGI(TAG, "ESPGeneric Stage 0A-0C");
    ESP_LOGI(TAG, "Target: %s; SDK: %s", CONFIG_IDF_TARGET, esp_get_idf_version());
    ESP_LOGI(TAG, "Free heap: %" PRIu32 " bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "Minimal boot complete");

    // Return to the ESP-IDF startup task: no application worker or polling loop.
}
