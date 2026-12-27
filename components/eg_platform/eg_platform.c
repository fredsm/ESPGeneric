#include "eg_platform.h"
#include "sdkconfig.h"
#include "esp_bit_defs.h"
#include "soc/soc_caps.h"

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define EG_ARCHITECTURE "xtensa"
#elif defined(CONFIG_IDF_TARGET_ESP32P4)
#define EG_ARCHITECTURE "riscv"
#else
#error "Unsupported ESPGeneric processor"
#endif

static const eg_platform_info_t info = {
    .target = CONFIG_IDF_TARGET,
    .architecture = EG_ARCHITECTURE,
    .silicon_gpio_mask = SOC_GPIO_VALID_GPIO_MASK,
    .capabilities = EG_CAP_GPIO
#if defined(SOC_WIFI_SUPPORTED) && SOC_WIFI_SUPPORTED
        | EG_CAP_WIFI
#endif
#if defined(SOC_BLE_SUPPORTED) && SOC_BLE_SUPPORTED
        | EG_CAP_BLE
#endif
#if defined(SOC_USB_OTG_SUPPORTED) && SOC_USB_OTG_SUPPORTED
        | EG_CAP_USB_OTG
#endif
#if defined(SOC_EMAC_SUPPORTED) && SOC_EMAC_SUPPORTED
        | EG_CAP_ETHERNET_MAC
#endif
#if defined(SOC_MIPI_DSI_SUPPORTED) && SOC_MIPI_DSI_SUPPORTED
        | EG_CAP_MIPI_DSI
#endif
#if defined(SOC_MIPI_CSI_SUPPORTED) && SOC_MIPI_CSI_SUPPORTED
        | EG_CAP_MIPI_CSI
#endif
#if defined(SOC_GPSPI_SUPPORTED) && SOC_GPSPI_SUPPORTED
        | EG_CAP_SPI
#endif
#if defined(SOC_I2C_SUPPORTED) && SOC_I2C_SUPPORTED
        | EG_CAP_I2C
#endif
#if defined(SOC_UART_SUPPORTED) && SOC_UART_SUPPORTED
        | EG_CAP_UART
#endif
#if defined(SOC_SDMMC_HOST_SUPPORTED) && SOC_SDMMC_HOST_SUPPORTED
        | EG_CAP_SDMMC
#endif
#if defined(SOC_SPIRAM_SUPPORTED) && SOC_SPIRAM_SUPPORTED
        | EG_CAP_PSRAM
#endif
};

const eg_platform_info_t *eg_platform_info(void)
{
    return &info;
}

bool eg_platform_gpio_exists(unsigned gpio)
{
    return gpio < 64u && (info.silicon_gpio_mask & (UINT64_C(1) << gpio)) != 0;
}
