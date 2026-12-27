#include "eg_system.h"
#include "esp_app_desc.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"

static eg_system_info_t info;

int32_t eg_system_init(void)
{
    const esp_app_desc_t *app = esp_app_get_description();
    info = (eg_system_info_t){
        .project = app->project_name, .version = app->version,
        .sdk = app->idf_ver, .reset_reason = (uint32_t)esp_reset_reason()
    };
    if (esp_efuse_mac_get_default(info.device_id) == ESP_OK) {
        uint8_t any = 0, all = UINT8_MAX;
        for (unsigned i = 0; i < sizeof(info.device_id); ++i) {
            any |= info.device_id[i];
            all &= info.device_id[i];
        }
        info.device_id_valid = any && all != UINT8_MAX && !(info.device_id[0] & 1);
    }
    if (!info.device_id_valid)
        for (unsigned i = 0; i < sizeof(info.device_id); ++i) info.device_id[i] = 0;
    return ESP_OK;
}

const eg_system_info_t *eg_system_info(void) { return &info; }
uint64_t eg_system_uptime_us(void) { return (uint64_t)esp_timer_get_time(); }
