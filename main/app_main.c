#include <inttypes.h>
#include "esp_log.h"
#include "esp_system.h"
#include "eg_board.h"
#include "eg_platform.h"

static const char *const TAG = "espgeneric";

void app_main(void)
{
    const eg_platform_info_t *platform = eg_platform_info();
    const eg_board_info_t *board = eg_board_info();
    ESP_LOGI(TAG, "ESPGeneric Stage 0D-0F");
    ESP_LOGI(TAG, "Target: %s (%s); SDK: %s",
             platform->target, platform->architecture, esp_get_idf_version());
    if (eg_board_init() != ESP_OK) {
        ESP_LOGE(TAG, "Board metadata validation failed; no hardware activated");
        return;
    }
    ESP_LOGI(TAG, "Board: %s / %s", board->id, board->variant);
    ESP_LOGI(TAG, "Configured flash: %u MiB; PSRAM: %u MiB (%s)",
             (unsigned)board->configured_flash_mb, (unsigned)board->configured_psram_mb,
             board->psram_mode);
    ESP_LOGI(TAG, "Silicon capability flags: 0x%" PRIx32, platform->capabilities);
    if (!board->routing_verified) {
        ESP_LOGI(TAG, "GPIO assignments disabled: routing unverified");
    }
    ESP_LOGI(TAG, "Free heap: %" PRIu32 " bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "Minimal boot complete");
}
