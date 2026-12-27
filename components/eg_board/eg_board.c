#include "eg_board.h"
#include "eg_board_generated.h"
#include "eg_platform.h"
#include <string.h>

static const eg_board_info_t info = {
    .id = EG_BOARD_ID,
    .variant = EG_BOARD_VARIANT,
    .target = EG_BOARD_TARGET,
    .psram_mode = EG_BOARD_PSRAM_MODE,
    .reserved_gpio_mask = EG_BOARD_RESERVED_GPIO_MASK,
    .assignable_gpio_mask = EG_BOARD_ASSIGNABLE_GPIO_MASK,
    .configured_flash_mb = EG_BOARD_FLASH_MB,
    .configured_psram_mb = EG_BOARD_PSRAM_MB,
    .routing_verified = EG_BOARD_ROUTING_VERIFIED,
    .native_radio = EG_BOARD_NATIVE_RADIO,
};

const eg_board_info_t *eg_board_info(void)
{
    return &info;
}

esp_err_t eg_board_init(void)
{
    const eg_platform_info_t *platform = eg_platform_info();
    if (strcmp(info.target, platform->target) != 0 ||
        ((info.reserved_gpio_mask | info.assignable_gpio_mask) & ~platform->silicon_gpio_mask) != 0 ||
        (info.assignable_gpio_mask & info.reserved_gpio_mask) != 0 ||
        (!info.routing_verified && info.assignable_gpio_mask != 0) ||
        (info.native_radio && !(platform->capabilities & EG_CAP_WIFI)) ||
        (info.configured_psram_mb && !(platform->capabilities & EG_CAP_PSRAM))) {
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_OK;
}

bool eg_board_gpio_assignable(unsigned gpio)
{
    return info.routing_verified && eg_platform_gpio_exists(gpio) &&
           (info.assignable_gpio_mask & (UINT64_C(1) << gpio)) != 0 &&
           !(info.reserved_gpio_mask & (UINT64_C(1) << gpio));
}
