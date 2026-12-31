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
#ifdef EG_CONSOLE_COOPERATIVE
static bool cooperative;
static unsigned waits,lines,closes,invalid,forced_timeout;
static int close_error;
#endif
#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
static bool blocking_vfs;
#endif
static int read_byte(void *buffer, uint32_t size, TickType_t wait)
{
    assert(active && size == 1);
#ifdef EG_CONSOLE_COOPERATIVE
    if (cooperative) {
        if (waits==1) { assert(wait==1); ++forced_timeout; return 0; }
        assert(wait==portMAX_DELAY);
    } else
#endif
    assert(wait == portMAX_DELAY);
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
#if CONFIG_VFS_SUPPORT_IO
    assert(blocking_vfs);
#else
    assert(!blocking_vfs);
#endif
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
#ifdef EG_CONSOLE_COOPERATIVE
    else if (cmd==EG_CONSOLE_INVALID && cooperative) ++invalid;
#endif
    else { assert(active); assert(cmd == EG_CONSOLE_HELP || cmd == EG_CONSOLE_EXIT); ++commands; }
}
#ifdef EG_CONSOLE_COOPERATIVE
static uint32_t wait_ms(void *ctx)
{
    (void)ctx;
    return ++waits==1 ? 1 : UINT32_MAX;
}
static bool custom(char *line,void *ctx)
{
    (void)ctx;
    assert(line[0]=='t');
    ++lines;
    return true;
}
static int32_t close_session(void *ctx)
{
    (void)ctx;
    assert(active);++closes;
    return close_error;
}
#endif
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
#ifdef EG_CONSOLE_COOPERATIVE
    cooperative=true;cleanup_error=0;
    const eg_console_hooks_t hooks={.line=custom,.wait_ms=wait_ms,.close=close_session};
    input="tool status\r\nxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\nexit\n";
    assert(eg_console_run_cooperative(handler,NULL,&hooks)==ESP_OK);
    assert(forced_timeout==1 && lines==1 && invalid==1 && closes==1);
    input="exit\n";close_error=-10;
    assert(eg_console_run_cooperative(handler,NULL,&hooks)==-10 && closes==2);
    input="";
    assert(eg_console_run_cooperative(handler,NULL,&hooks)==ESP_FAIL && closes==3);
#endif
    return 0;
}
