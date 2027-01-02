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
#if CONFIG_VFS_SUPPORT_IO
#include "driver/usb_serial_jtag_vfs.h"
#endif
#include <stdio.h>
#endif

#if defined(EG_CONSOLE_PANEL) || defined(EG_CONSOLE_FIRMWARE_UPDATE)
static void clear_line(eg_console_parser_t *p)
{volatile char *v=p->line;for(unsigned i=0;i<sizeof(p->line);++i)v[i]=0;}
#endif
static int32_t run(eg_console_handler_t handler, void *context
#ifdef EG_CONSOLE_COOPERATIVE
                   , const eg_console_hooks_t *hooks
#endif
                   )
{
#if defined(CONFIG_ESP_CONSOLE_UART) || defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    if (!handler) return ESP_ERR_INVALID_ARG;
    /* Only attach RX to the already SDK-configured primary console. */
#if defined(CONFIG_ESP_CONSOLE_UART)
    esp_err_t error = uart_driver_install(CONFIG_ESP_CONSOLE_UART_NUM, 256, 0, 0, NULL, 0);
#else
    usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 256, .tx_buffer_size = 256};
    esp_err_t error = usb_serial_jtag_driver_install(&cfg);
#if CONFIG_VFS_SUPPORT_IO
    if (error == ESP_OK) usb_serial_jtag_vfs_use_driver();
#endif
#endif
    if (error != ESP_OK) return error;
    eg_console_parser_t parser = {0};
    handler(EG_CONSOLE_STARTED, context);
    while (true) {
        uint8_t byte;
        TickType_t wait=portMAX_DELAY;
#ifdef EG_CONSOLE_COOPERATIVE
        if (hooks) {
            uint32_t ms=hooks->wait_ms(hooks->context);
            if (ms!=UINT32_MAX) {
                if (ms>60000) ms=60000;
                uint64_t ticks=((uint64_t)ms*configTICK_RATE_HZ+999)/1000;
                wait=(TickType_t)(ticks ? ticks : 1);
                if (wait==portMAX_DELAY) --wait;
            }
        }
#endif
#if defined(CONFIG_ESP_CONSOLE_UART)
        const int count = uart_read_bytes(CONFIG_ESP_CONSOLE_UART_NUM, &byte, 1, wait);
#else
        const int count = usb_serial_jtag_read_bytes(&byte, 1, wait);
#endif
#ifdef EG_CONSOLE_COOPERATIVE
        if (hooks && wait!=portMAX_DELAY && count==0) continue;
#endif
        if (count != 1) { error = ESP_FAIL; break; }
        const eg_console_command_t command = eg_console_feed(&parser, byte);
#ifdef EG_CONSOLE_COOPERATIVE
        if (hooks && command==EG_CONSOLE_INVALID && parser.line[0] &&
            hooks->line(parser.line,hooks->context)) {
#if defined(EG_CONSOLE_PANEL) || defined(EG_CONSOLE_FIRMWARE_UPDATE)
            clear_line(&parser);
#endif
#ifdef EG_CONSOLE_FIRMWARE_UPDATE
            if(hooks->stop_requested&&*hooks->stop_requested){handler(EG_CONSOLE_EXIT,context);break;}
#endif
            continue;
        }
#endif
        if (command != EG_CONSOLE_NONE) handler(command, context);
#if defined(EG_CONSOLE_PANEL) || defined(EG_CONSOLE_FIRMWARE_UPDATE)
        if(command!=EG_CONSOLE_NONE)clear_line(&parser);
#endif
        if (command == EG_CONSOLE_EXIT) break;
    }
#if defined(EG_CONSOLE_PANEL) || defined(EG_CONSOLE_FIRMWARE_UPDATE)
    clear_line(&parser);
#endif
#ifdef EG_CONSOLE_COOPERATIVE
    if (hooks) {
        esp_err_t closed=hooks->close(hooks->context);
        if (!error) error=closed;
    }
#endif
#if defined(CONFIG_ESP_CONSOLE_UART)
    const esp_err_t cleanup = uart_driver_delete(CONFIG_ESP_CONSOLE_UART_NUM);
#else
    fflush(stdout);
#if CONFIG_VFS_SUPPORT_IO
    usb_serial_jtag_vfs_use_nonblocking();
#endif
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


int32_t eg_console_run(eg_console_handler_t handler, void *context)
{
    return run(handler,context
#ifdef EG_CONSOLE_COOPERATIVE
               ,NULL
#endif
               );
}
#ifdef EG_CONSOLE_COOPERATIVE
int32_t eg_console_run_cooperative(eg_console_handler_t handler, void *context,
                                   const eg_console_hooks_t *hooks)
{
    if (!hooks || !hooks->line || !hooks->wait_ms || !hooks->close) return ESP_ERR_INVALID_ARG;
    return run(handler,context,hooks);
}
#endif

#ifdef EG_STUDIO_RX
/* The UI task owns this transport instead of a second reader. */
static eg_console_parser_t panel_parser;
static bool attached;
bool eg_panel_rx_open(void)
{
    if(attached)return false;
    /* Only attach RX to the already SDK-configured primary console. */
#if defined(CONFIG_ESP_CONSOLE_UART)
    esp_err_t error = uart_driver_install(CONFIG_ESP_CONSOLE_UART_NUM, 256, 0, 0, NULL, 0);
#else
    usb_serial_jtag_driver_config_t cfg = {.rx_buffer_size = 256, .tx_buffer_size = 256};
    esp_err_t error = usb_serial_jtag_driver_install(&cfg);
#if CONFIG_VFS_SUPPORT_IO
    if (error == ESP_OK) usb_serial_jtag_vfs_use_driver();
#endif
#endif

    attached=error==ESP_OK;
    return attached;
}
void eg_panel_rx_step(void (*line)(char *))
{
    if(!attached)return;
    for(unsigned i=0;i<64;i++){
        uint8_t byte;
        TickType_t wait=0;
#if defined(CONFIG_ESP_CONSOLE_UART)
        const int count = uart_read_bytes(CONFIG_ESP_CONSOLE_UART_NUM, &byte, 1, wait);
#else
        const int count = usb_serial_jtag_read_bytes(&byte, 1, wait);
#endif

        if(count!=1)return;
        eg_console_command_t cmd=eg_console_feed(&panel_parser,byte);
        if(cmd==EG_CONSOLE_NONE)continue;
        if(cmd==EG_CONSOLE_INVALID && panel_parser.line[0])line(panel_parser.line);
        clear_line(&panel_parser);
        return;
    }
}
void eg_panel_rx_close(void)
{
    if(!attached)return;
    clear_line(&panel_parser);
    panel_parser=(eg_console_parser_t){0};
#if defined(CONFIG_ESP_CONSOLE_UART)
    const esp_err_t cleanup = uart_driver_delete(CONFIG_ESP_CONSOLE_UART_NUM);
#else
    fflush(stdout);
#if CONFIG_VFS_SUPPORT_IO
    usb_serial_jtag_vfs_use_nonblocking();
#endif
    const esp_err_t cleanup = usb_serial_jtag_driver_uninstall();
#endif

    if(cleanup==ESP_OK)attached=false;
}
#endif
