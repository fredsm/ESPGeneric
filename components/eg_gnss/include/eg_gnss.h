#pragma once
#include "eg_peripherals.h"
#include "eg_uart.h"
#include "eg_utc.h"
#ifdef __cplusplus
extern "C" {
#endif
#include "eg_fix.h"
typedef struct {
    eg_uart_t uart;
    eg_resources_t *resources;
    eg_gnss_fix_t fix;
    eg_gnss_gga_t gga;
    uint64_t last_poll;
    char line[EG_GNSS_LINE_BYTES];
    uint8_t length;
    bool polled,draining;
} eg_gnss_t;
/* RX only. Start/stop claims/releases the native UART; receiver supply is
 * board-managed, not switched by this provider. Poll at least every 250 ms
 * and often enough to avoid the native 256-byte ring filling. */
esp_err_t eg_gnss_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_gnss_poll(eg_gnss_t *s,uint64_t now);
esp_err_t eg_gnss_snapshot(const eg_gnss_t *s,uint64_t now,eg_gnss_fix_t *out);
esp_err_t eg_gnss_close(void *context);
#define EG_GNSS_PROVIDER {.driver="gnss-nmea",.kind=EG_BOARD_UART,.open=eg_gnss_open,.close=eg_gnss_close}
#ifdef __cplusplus
}
#endif
