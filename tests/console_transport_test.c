#include <assert.h>
#include <stddef.h>
#include "eg_console.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#if defined(CONFIG_ESP_CONSOLE_UART)
#include "driver/uart.h"
#else
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#endif

static const char *input;
static int install_error, cleanup_error;
static unsigned installed, removed, started, stopped, commands;
static bool active;
#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
static bool blocking_vfs;
#endif
static int read_byte(void *buffer, uint32_t size, TickType_t wait)
{
    assert(active && size == 1 && wait == portMAX_DELAY);
    if (!*input) return 0;
    *(uint8_t *)buffer = (uint8_t)*input++;
    return 1;
}
static esp_err_t install(void)
{
    assert(!active);
    ++installed;
    if (install_error) return install_error;
    active = true;
    return ESP_OK;
}
static esp_err_t uninstall(void)
{
    assert(active);
    active = false;
    ++removed;
    return cleanup_error;
}
#if defined(CONFIG_ESP_CONSOLE_UART)
esp_err_t uart_driver_install(int port, int rx, int tx, int queues, void *queue, int flags)
{
    assert(port == 0 && rx == 256 && tx == 0 && queues == 0 && !queue && !flags);
    return install();
}
int uart_read_bytes(int port, void *buffer, uint32_t size, TickType_t wait)
{
    assert(port == 0);
    return read_byte(buffer, size, wait);
}
esp_err_t uart_driver_delete(int port) { assert(port == 0); return uninstall(); }
#else
esp_err_t usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t *cfg)
{
    assert(cfg->rx_buffer_size == 256 && cfg->tx_buffer_size == 256);
    return install();
}
int usb_serial_jtag_read_bytes(void *buffer, uint32_t size, TickType_t wait)
{
    assert(blocking_vfs);
    return read_byte(buffer, size, wait);
}
esp_err_t usb_serial_jtag_driver_uninstall(void) { assert(!blocking_vfs); return uninstall(); }
void usb_serial_jtag_vfs_use_driver(void) { assert(active && !blocking_vfs); blocking_vfs = true; }
void usb_serial_jtag_vfs_use_nonblocking(void) { assert(active && blocking_vfs); blocking_vfs = false; }
#endif

static void handler(eg_console_command_t cmd, void *context)
{
    (void)context;
    if (cmd == EG_CONSOLE_STARTED) { assert(active); ++started; }
    else if (cmd == EG_CONSOLE_STOPPED) { assert(!active); ++stopped; }
    else { assert(active); assert(cmd == EG_CONSOLE_HELP || cmd == EG_CONSOLE_EXIT); ++commands; }
}
int main(void)
{
    assert(eg_console_run(NULL, NULL) == ESP_ERR_INVALID_ARG && !installed);
    install_error = -7;
    assert(eg_console_run(handler, NULL) == -7 && installed == 1 && !started && !removed);
    install_error = 0;
    input = "help\r\nexit\n";
    assert(eg_console_run(handler, NULL) == ESP_OK);
    assert(installed == 2 && removed == 1 && started == 1 && stopped == 1 && commands == 2);
    input = "";
    assert(eg_console_run(handler, NULL) == ESP_FAIL && removed == 2 && stopped == 2);
    input = "exit\n";
    cleanup_error = -9;
    assert(eg_console_run(handler, NULL) == -9 && removed == 3 && stopped == 3);
    input = "";
    assert(eg_console_run(handler, NULL) == ESP_FAIL && removed == 4 && stopped == 4);
    return 0;
}
