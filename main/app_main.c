#include <inttypes.h>
#include "esp_log.h"
#include "esp_system.h"
#include "eg_board.h"
#include "eg_platform.h"
#include "eg_system.h"
#include "eg_lifecycle.h"
#include "eg_features_generated.h"
#ifdef EG_BUILD_HAS_DIAGNOSTICS
#include "eg_diagnostics.h"
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
#include "eg_diag_loopback.h"
#endif

static const char *const TAG = "espgeneric";
enum { M_PLATFORM, M_SYSTEM, M_BOARD, M_DIAGNOSTICS, M_LOOPBACK };
static eg_event_bus_t events;
static eg_lifecycle_t lifecycle;

static int32_t system_init(void)
{
    const int32_t error = eg_system_init();
    if (error) return error;
    const eg_system_info_t *info = eg_system_info();
    ESP_LOGI(TAG, "%s %s; SDK: %s; reset: %" PRIu32 "; identity: %s",
             info->project, info->version, info->sdk, info->reset_reason,
             info->device_id_valid ? "available" : "unavailable");
    return ESP_OK;
}

static int32_t board_init(void)
{
    const esp_err_t error = eg_board_init();
    if (error != ESP_OK) return error;
    const eg_platform_info_t *platform = eg_platform_info();
    const eg_board_info_t *board = eg_board_info();
    ESP_LOGI(TAG, "Board: %s / %s", board->id, board->variant);
    ESP_LOGI(TAG, "Configured flash: %u MiB; PSRAM: %u MiB (%s)",
             (unsigned)board->configured_flash_mb, (unsigned)board->configured_psram_mb,
             board->psram_mode);
    ESP_LOGI(TAG, "Silicon capability flags: 0x%" PRIx32, platform->capabilities);
    if (!board->routing_verified) ESP_LOGI(TAG, "GPIO assignments disabled: routing unverified");
    return ESP_OK;
}

#ifdef EG_BUILD_HAS_DIAGNOSTICS
static int32_t diagnostics_init(void)
{
    eg_diagnostics_report();
    return ESP_OK;
}
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
static int32_t loopback_init(void)
{
    const uint32_t probe = eg_platform_info()->capabilities;
    if (eg_diag_loopback_exchange(probe) != probe) return ESP_FAIL;
    ESP_LOGI(TAG, "Software diagnostic loopback OK");
    return ESP_OK;
}
#endif

static const eg_manager_t managers[] = {
    {.id=M_PLATFORM, .name="platform", .flags=EG_MANAGER_REQUIRED},
    {.id=M_SYSTEM, .name="system", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_PLATFORM), .init=system_init},
    {.id=M_BOARD, .name="board", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_SYSTEM), .init=board_init},
#ifdef EG_BUILD_HAS_DIAGNOSTICS
    {.id=M_DIAGNOSTICS, .name="diagnostics", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_BOARD), .init=diagnostics_init},
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
    {.id=M_LOOPBACK, .name="loopback", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_DIAGNOSTICS), .init=loopback_init},
#endif
};

static void observe(const eg_event_t *event, void *context)
{
    (void)context;
    if (event->type == EG_EVENT_MANAGER_STATE &&
        (event->detail == EG_MANAGER_FAILED || event->detail == EG_MANAGER_BLOCKED ||
         event->detail == EG_MANAGER_CLEANUP_FAILED)) {
        const char *name = "unknown";
        for (unsigned i = 0; i < sizeof(managers) / sizeof(managers[0]); ++i)
            if (managers[i].id == event->source) name = managers[i].name;
        ESP_LOGE(TAG, "Manager %s: state %u, error %" PRId32,
                 name, (unsigned)event->detail, event->value);
    }
}

void app_main(void)
{
    const eg_platform_info_t *platform = eg_platform_info();
    ESP_LOGI(TAG, "ESPGeneric Stage 0M-0O; target %s (%s)",
             platform->target, platform->architecture);
    eg_events_init(&events);
    eg_events_subscribe(&events, EG_EVENT_MANAGER_STATE, observe, NULL);
    if (!eg_lifecycle_init(&lifecycle, managers, sizeof(managers) / sizeof(managers[0]), &events))
        ESP_LOGE(TAG, "Invalid manager registry");
    const eg_boot_mode_t mode = eg_lifecycle_boot(&lifecycle, false);
    if (mode == EG_BOOT_SAFE) {
        ESP_LOGE(TAG, "Safe boot: peripheral activation suppressed");
        return;
    }
    ESP_LOGI(TAG, "Boot %s; free heap: %" PRIu32 " bytes; uptime: %" PRIu64 " us",
             mode == EG_BOOT_NORMAL ? "complete" : "degraded",
             esp_get_free_heap_size(), eg_system_uptime_us());
}
