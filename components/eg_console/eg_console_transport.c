#include "eg_console.h"
#include "esp_err.h"
#include "sdkconfig.h"
#if defined(CONFIG_ESP_MAIN_TASK_AFFINITY_NO_AFFINITY)
#error "The local console requires a pinned main task for native interrupt-driver cleanup"
#endif
#if !defined(CONFIG_ESP_CONSOLE_UART) && !defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
#error "serial-console requires a primary UART or USB Serial/JTAG console"
#endif
#include "freertos/FreeRTOS.h"
#if defined(CONFIG_ESP_CONSOLE_UART)
#include "driver/uart.h"
#elif defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include <stdio.h>
#endif

int32_t eg_console_run(eg_console_handler_t handler, void *context)
{
#if defined(CONFIG_ESP_CONSOLE_UART) || defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    if (!handler) return ESP_ERR_INVALID_ARG;
    /* Only attach RX to the already SDK-configured primary console. */
#if defined(CONFIG_ESP_CONSOLE_UART)
    esp_err_t error = uart_driver_install(CONFIG_ESP_CONSOLE_UART_NUM, 256, 0, 0, NULL, 0);
#else
    usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 256, .tx_buffer_size = 256};
    esp_err_t error = usb_serial_jtag_driver_install(&cfg);
    if (error == ESP_OK) usb_serial_jtag_vfs_use_driver();
#endif
    if (error != ESP_OK) return error;
    eg_console_parser_t parser = {0};
    handler(EG_CONSOLE_STARTED, context);
    while (true) {
        uint8_t byte;
#if defined(CONFIG_ESP_CONSOLE_UART)
        const int count = uart_read_bytes(CONFIG_ESP_CONSOLE_UART_NUM, &byte, 1, portMAX_DELAY);
#else
        const int count = usb_serial_jtag_read_bytes(&byte, 1, portMAX_DELAY);
#endif
        if (count != 1) { error = ESP_FAIL; break; }
        const eg_console_command_t command = eg_console_feed(&parser, byte);
        if (command != EG_CONSOLE_NONE) handler(command, context);
        if (command == EG_CONSOLE_EXIT) break;
    }
#if defined(CONFIG_ESP_CONSOLE_UART)
    const esp_err_t cleanup = uart_driver_delete(CONFIG_ESP_CONSOLE_UART_NUM);
#else
    fflush(stdout);
    usb_serial_jtag_vfs_use_nonblocking();
    const esp_err_t cleanup = usb_serial_jtag_driver_uninstall();
#endif
    handler(EG_CONSOLE_STOPPED, context);
    return error == ESP_OK ? cleanup : error;
#else
    (void)handler;
    (void)context;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
