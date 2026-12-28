#include "eg_board.h"
#include "eg_board_generated.h"
#include "eg_board_bindings_generated.h"
#include "eg_platform.h"
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_board_device_t)==20, "board device record must not grow");
#endif

static const eg_board_info_t info = {
    .id = EG_BOARD_ID,
    .variant = EG_BOARD_VARIANT,
    .target = EG_BOARD_TARGET,
    .psram_mode = EG_BOARD_PSRAM_MODE,
    .reserved_gpio_mask = EG_BOARD_RESERVED_GPIO_MASK,
    .assignable_gpio_mask = EG_BOARD_ASSIGNABLE_GPIO_MASK,
    .schema_version = EG_BOARD_SCHEMA_VERSION,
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
        (EG_BOARD_INPUT_ONLY_MASK & ~info.assignable_gpio_mask) != 0 ||
        (EG_BOARD_I2C_MASK && !(platform->capabilities & EG_CAP_I2C)) ||
        (EG_BOARD_SPI_MASK && !(platform->capabilities & EG_CAP_SPI)) ||
        (EG_BOARD_UART_MASK && !(platform->capabilities & EG_CAP_UART)) ||
        (EG_BOARD_SDMMC_MASK && !(platform->capabilities & EG_CAP_SDMMC)) ||
        (!info.routing_verified && (EG_BOARD_INTERFACE_COUNT || EG_BOARD_DEVICE_COUNT)) ||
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

bool eg_board_gpio_output_assignable(unsigned gpio)
{
    return info.schema_version == 2 && eg_board_gpio_assignable(gpio) &&
           !(EG_BOARD_INPUT_ONLY_MASK & (UINT64_C(1) << gpio));
}

uint16_t eg_board_controller_mask(eg_board_kind_t kind)
{
    if (!info.routing_verified) return 0;
    switch (kind) {
    case EG_BOARD_I2C: return EG_BOARD_I2C_MASK;
    case EG_BOARD_SPI: return EG_BOARD_SPI_MASK;
    case EG_BOARD_UART: return EG_BOARD_UART_MASK;
    case EG_BOARD_SDMMC: return EG_BOARD_SDMMC_MASK;
    default: return 0;
    }
}

const eg_board_interface_t *eg_board_interfaces(size_t *count)
{
    if (count) *count = EG_BOARD_INTERFACE_COUNT;
#if EG_BOARD_INTERFACE_COUNT
    return board_interfaces;
#else
    return NULL;
#endif
}

const eg_board_device_t *eg_board_devices(size_t *count)
{
    if (count) *count = EG_BOARD_DEVICE_COUNT;
#if EG_BOARD_DEVICE_COUNT
    return board_devices;
#else
    return NULL;
#endif
}

const eg_board_interface_t *eg_board_find_interface(const char *id)
{
    size_t count;
    const eg_board_interface_t *entries = eg_board_interfaces(&count);
    if (id)
        for (size_t i = 0; i < count; ++i)
            if (strcmp(entries[i].id, id) == 0) return &entries[i];
    return NULL;
}

const eg_board_device_t *eg_board_find_device(const char *id)
{
    size_t count;
    const eg_board_device_t *entries = eg_board_devices(&count);
    if (id)
        for (size_t i = 0; i < count; ++i)
            if (strcmp(entries[i].id, id) == 0) return &entries[i];
    return NULL;
}

bool eg_board_has_companion(void)
{
#ifdef EG_BOARD_HAS_COMPANION
    return EG_BOARD_HAS_COMPANION;
#else
    return false;
#endif
}

const eg_board_ethernet_t *eg_board_ethernet(void)
{
#if defined(EG_BOARD_HAS_ETHERNET) && EG_BOARD_HAS_ETHERNET
    return &board_ethernet;
#else
    return NULL;
#endif
}

const eg_board_battery_adc_t *eg_board_battery_adc(void)
{
#if defined(EG_BOARD_HAS_BATTERY_ADC) && EG_BOARD_HAS_BATTERY_ADC
    return &board_battery_adc;
#else
    return NULL;
#endif
}

const eg_board_lcd_spi_t *eg_board_lcd_spi(void)
{
#if defined(EG_BOARD_HAS_LCD_SPI) && EG_BOARD_HAS_LCD_SPI
    return &board_lcd_spi;
#else
    return NULL;
#endif
}

const eg_board_lcd_rgb_t *eg_board_lcd_rgb(void)
{
#if defined(EG_BOARD_HAS_LCD_RGB) && EG_BOARD_HAS_LCD_RGB
    return &board_lcd_rgb;
#else
    return NULL;
#endif
}

const eg_board_lcd_dsi_t *eg_board_lcd_dsi(void)
{
#if defined(EG_BOARD_HAS_LCD_DSI) && EG_BOARD_HAS_LCD_DSI
    return &board_lcd_dsi;
#else
    return NULL;
#endif
}

const eg_board_touch_t *eg_board_touch(void)
{
#if defined(EG_BOARD_HAS_TOUCH) && EG_BOARD_HAS_TOUCH
    return &board_touch;
#else
    return NULL;
#endif
}

const eg_board_button_t *eg_board_buttons(size_t *count)
{
#if defined(EG_BOARD_BUTTON_COUNT) && EG_BOARD_BUTTON_COUNT
    if(count)*count=EG_BOARD_BUTTON_COUNT;
    return board_buttons;
#else
    if(count)*count=0;
    return NULL;
#endif
}
const eg_board_encoder_t *eg_board_encoder(void)
{
#if defined(EG_BOARD_HAS_ENCODER) && EG_BOARD_HAS_ENCODER
    return &board_encoder;
#else
    return NULL;
#endif
}

uint32_t eg_board_declared_capabilities(void)
{
    uint32_t declared = 0;
    if (eg_board_lcd_dsi()) declared |= eg_platform_info()->capabilities & EG_CAP_MIPI_DSI;
    const eg_board_ethernet_t *eth = eg_board_ethernet();
    if (eth && eth->kind == EG_BOARD_ETH_IP101)
        declared |= eg_platform_info()->capabilities & EG_CAP_ETHERNET_MAC;
#if EG_BOARD_NATIVE_RADIO
    declared |= eg_platform_info()->capabilities & (EG_CAP_WIFI | EG_CAP_BLE);
#endif
#if EG_BOARD_PSRAM_MB
    declared |= EG_CAP_PSRAM;
#endif
#if EG_BOARD_ROUTING_VERIFIED
#if EG_BOARD_I2C_MASK
    declared |= EG_CAP_I2C;
#endif
#if EG_BOARD_SPI_MASK
    declared |= EG_CAP_SPI;
#endif
#if EG_BOARD_UART_MASK
    declared |= EG_CAP_UART;
#endif
#if EG_BOARD_SDMMC_MASK
    declared |= EG_CAP_SDMMC;
#endif
#if EG_BOARD_DEVICE_COUNT
    for (size_t i = 0; i < EG_BOARD_DEVICE_COUNT; ++i) {
        if (board_devices[i].kind == EG_BOARD_GPIO) {
            declared |= EG_CAP_GPIO;
            break;
        }
    }
#endif
#endif
    return declared;
}
