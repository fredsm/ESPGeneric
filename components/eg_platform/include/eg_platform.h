#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EG_CAP_WIFI = 1u << 0, EG_CAP_BLE = 1u << 1,
    EG_CAP_USB_OTG = 1u << 2, EG_CAP_ETHERNET_MAC = 1u << 3,
    EG_CAP_MIPI_DSI = 1u << 4, EG_CAP_MIPI_CSI = 1u << 5,
    EG_CAP_SPI = 1u << 6, EG_CAP_I2C = 1u << 7,
    EG_CAP_UART = 1u << 8, EG_CAP_SDMMC = 1u << 9,
    EG_CAP_PSRAM = 1u << 10,
    EG_CAP_GPIO = 1u << 14 /* preserve existing software bits 11–13 */
} eg_platform_capability_t;

typedef struct {
    const char *target;
    const char *architecture;
    uint64_t silicon_gpio_mask;
    uint32_t capabilities;
} eg_platform_info_t;

// Silicon support only. This is not permission to configure a board pin.
const eg_platform_info_t *eg_platform_info(void);
bool eg_platform_gpio_exists(unsigned gpio);

#ifdef __cplusplus
}
#endif
