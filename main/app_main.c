#include <inttypes.h>
#include "esp_log.h"
#include "esp_system.h"
#include "eg_board.h"
#include "eg_platform.h"
#include "eg_system.h"
#include "eg_lifecycle.h"
#include "eg_resources.h"
#include "eg_memory.h"
#include "eg_capabilities.h"
#include "sdkconfig.h"
#include "eg_features_generated.h"
#ifdef EG_BUILD_HAS_DIAGNOSTICS
#include "eg_diagnostics.h"
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
#include "eg_diag_loopback.h"
#endif

static const char *const TAG = "espgeneric";
enum { M_PLATFORM, M_SYSTEM, M_BOARD, M_DIAGNOSTICS, M_LOOPBACK, M_RESOURCES, M_CAPABILITIES };
_Static_assert(EG_RESOURCE_OWNER_LIMIT == EG_MANAGER_LIMIT, "owner IDs must match manager IDs");
static eg_event_bus_t events;
static eg_lifecycle_t lifecycle;
static eg_resources_t resources;
static eg_capabilities_t capabilities;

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

static int32_t resources_init(void)
{
    const eg_board_info_t *board = eg_board_info();
    const eg_resource_policy_t policy = {
        .gpio = eg_resources_gpio_policy(eg_platform_info()->silicon_gpio_mask,
                                       board->assignable_gpio_mask,
                                       board->reserved_gpio_mask, board->routing_verified)
        /* Controller permissions remain zero until board profiles explicitly
         * describe controller routing and reservations. */
    };
    eg_resources_init(&resources, &policy);
    ESP_LOGI(TAG, "Resource policy: assignable GPIO mask 0x%" PRIx64
             "; claims %u/%u", resources.policy.gpio,
             (unsigned)resources.count, (unsigned)EG_RESOURCE_LIMIT);
    return ESP_OK;
}

static int32_t capabilities_init(void)
{
    const eg_board_info_t *board = eg_board_info();
    const uint32_t silicon = eg_platform_info()->capabilities;
    uint32_t declared = board->native_radio ? silicon & (EG_CAP_WIFI | EG_CAP_BLE) : 0;
    if (board->configured_psram_mb) declared |= EG_CAP_PSRAM;
    uint32_t compiled = 0;
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
    compiled |= EG_CAP_PSRAM;
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTICS
    compiled |= EG_CAP_DIAGNOSTICS;
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
    compiled |= EG_CAP_DIAGNOSTIC_LOOPBACK;
#endif
    return eg_capabilities_init(&capabilities, silicon, declared, compiled)
        ? ESP_OK : ESP_ERR_INVALID_STATE;
}

/* Use authoritative lifecycle state, not best-effort event delivery. */
static void report_runtime(void)
{
    eg_memory_info_t memory;
    eg_memory_snapshot(&memory);
    if (lifecycle.states[M_CAPABILITIES] == EG_MANAGER_ACTIVE) {
        if (memory.psram.total)
            eg_capabilities_set_ready(&capabilities, EG_CAP_PSRAM, true);
        if (lifecycle.states[M_DIAGNOSTICS] == EG_MANAGER_ACTIVE)
            eg_capabilities_set_ready(&capabilities, EG_CAP_DIAGNOSTICS, true);
        if (lifecycle.states[M_LOOPBACK] == EG_MANAGER_ACTIVE)
            eg_capabilities_set_ready(&capabilities, EG_CAP_DIAGNOSTIC_LOOPBACK, true);
    }
    ESP_LOGI(TAG, "Capabilities: silicon=0x%" PRIx32 " board=0x%" PRIx32
             " compiled=0x%" PRIx32 " ready=0x%" PRIx32,
             capabilities.silicon, capabilities.board, capabilities.compiled, capabilities.ready);
    ESP_LOGI(TAG, "Internal heap: total=%zu free=%zu min=%zu largest=%zu",
             memory.internal.total, memory.internal.free,
             memory.internal.minimum_free, memory.internal.largest_free);
    ESP_LOGI(TAG, "PSRAM heap: total=%zu free=%zu min=%zu largest=%zu",
             memory.psram.total, memory.psram.free,
             memory.psram.minimum_free, memory.psram.largest_free);
    if (eg_board_info()->configured_psram_mb && !memory.psram.total)
        ESP_LOGW(TAG, "Configured PSRAM has no registered byte-addressable heap");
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
    {.id=M_RESOURCES, .name="resources", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_BOARD), .init=resources_init},
    {.id=M_CAPABILITIES, .name="capabilities", .flags=EG_MANAGER_REQUIRED,
     .dependencies=EG_MANAGER_BIT(M_RESOURCES), .init=capabilities_init},
#ifdef EG_BUILD_HAS_DIAGNOSTICS
    {.id=M_DIAGNOSTICS, .name="diagnostics", .flags=EG_MANAGER_BOOT,
     .dependencies=EG_MANAGER_BIT(M_CAPABILITIES), .init=diagnostics_init},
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
    ESP_LOGI(TAG, "ESPGeneric Stage 0P-0R; target %s (%s)",
             platform->target, platform->architecture);
    eg_events_init(&events);
    eg_events_subscribe(&events, EG_EVENT_MANAGER_STATE, observe, NULL);
    if (!eg_lifecycle_init(&lifecycle, managers, sizeof(managers) / sizeof(managers[0]), &events))
        ESP_LOGE(TAG, "Invalid manager registry");
    const eg_boot_mode_t mode = eg_lifecycle_boot(&lifecycle, false);
    report_runtime();
    if (mode == EG_BOOT_SAFE) {
        ESP_LOGE(TAG, "Safe boot: peripheral activation suppressed");
        return;
    }
    ESP_LOGI(TAG, "Boot %s; free heap: %" PRIu32 " bytes; uptime: %" PRIu64 " us",
             mode == EG_BOOT_NORMAL ? "complete" : "degraded",
             esp_get_free_heap_size(), eg_system_uptime_us());
}
