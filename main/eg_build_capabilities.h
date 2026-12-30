#pragma once
#include "eg_capabilities.h"
#include "sdkconfig.h"
#include "eg_features_generated.h"

/* Only the host-resolved providers are compiled, independent of board
 * declarations and of runtime readiness. No table or dynamic discovery. */
static inline uint32_t eg_build_compiled_capabilities(void)
{
    uint32_t compiled = 0;
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
    compiled |= EG_CAP_PSRAM;
#endif
#ifdef EG_BUILD_HAS_GPIO
    compiled |= EG_CAP_GPIO;
#endif
#ifdef EG_BUILD_HAS_I2C
    compiled |= EG_CAP_I2C;
#endif
#ifdef EG_BUILD_HAS_SPI
    compiled |= EG_CAP_SPI;
#endif
#ifdef EG_BUILD_HAS_UART
    compiled |= EG_CAP_UART;
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTICS
    compiled |= EG_CAP_DIAGNOSTICS;
#endif
#ifdef EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK
    compiled |= EG_CAP_DIAGNOSTIC_LOOPBACK;
#endif
#ifdef EG_BUILD_HAS_BLE_NATIVE
    compiled |= EG_CAP_BLE;
#endif
#ifdef EG_BUILD_HAS_WIFI_NATIVE
    compiled |= EG_CAP_WIFI;
#endif
#ifdef EG_BUILD_HAS_ETHERNET_NATIVE
    compiled |= EG_CAP_ETHERNET_MAC;
#endif
#ifdef EG_BUILD_HAS_NETWORK
    compiled |= EG_CAP_NETWORK;
#endif
#ifdef EG_BUILD_HAS_CONNECTIVITY
    compiled |= EG_CAP_CONNECTIVITY;
#endif
#ifdef EG_BUILD_HAS_BATTERY
    compiled |= EG_CAP_BATTERY;
#endif
#ifdef EG_BUILD_HAS_POWER
    compiled |= EG_CAP_POWER;
#endif
#ifdef EG_BUILD_HAS_STORAGE
    compiled |= EG_CAP_STORAGE;
#endif
#ifdef EG_BUILD_HAS_SERIAL_CONSOLE
    compiled |= EG_CAP_SERIAL_CONSOLE;
#endif
#ifdef EG_BUILD_HAS_LCD_DSI
    compiled |= EG_CAP_MIPI_DSI;
#endif
#ifdef EG_BUILD_HAS_DISPLAY
    compiled |= EG_CAP_DISPLAY;
#endif
#ifdef EG_BUILD_HAS_TOUCH
    compiled |= EG_CAP_TOUCH;
#endif
#ifdef EG_BUILD_HAS_INPUT
    compiled |= EG_CAP_INPUT;
#endif
#ifdef EG_BUILD_HAS_TOOL_RUNTIME
    compiled |= EG_CAP_TOOLS;
#endif
#ifdef EG_BUILD_HAS_UI_MANAGER
    compiled |= EG_CAP_UI;
#endif
#ifdef EG_BUILD_HAS_UI_KEYBOARD
    compiled |= EG_CAP_KEYBOARD;
#endif
#ifdef EG_BUILD_HAS_PERIPHERAL_MANAGER
    compiled |= EG_CAP_PERIPHERALS;
#endif
#ifdef EG_BUILD_HAS_MANAGEMENT
    compiled |= EG_CAP_MANAGEMENT;
#endif
#ifdef EG_BUILD_HAS_AUTOMATION
    compiled |= EG_CAP_AUTOMATION;
#endif
#ifdef EG_BUILD_HAS_OTA
    compiled |= EG_CAP_OTA;
#endif
    return compiled;
}
