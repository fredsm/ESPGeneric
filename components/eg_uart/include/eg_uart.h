#pragma once
#include "eg_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_UART_RX_BUFFER_BYTES 256u
#define EG_UART_MAX_TRANSFER 128u
#define EG_UART_MAX_TIMEOUT_MS 1000u

/* Initially zeroed, caller-owned, single-owner-task handle. Never move or
 * reinitialize while bound, including after a failed cleanup. No wrapper
 * queue, worker task, heap or retained application buffer. */
typedef struct {
    eg_driver_t driver;
    bool installed, pins_attempted;
} eg_uart_t;

/* Verified logical device, exclusive HP UART controller and declared pins.
 * Board rate, fixed 8N1, no flow control, no UART0/console or LP UART.
 * driver_id must match the board device (use "uart" for generic transport). */
esp_err_t eg_uart_open(eg_uart_t *uart, eg_resources_t *resources,
                       uint8_t owner, const char *device_id, const char *driver_id);

/* Closing with TX still busy returns ESP_ERR_TIMEOUT, retaining the active
 * binding. Explicitly wait for TX idle and retry; never silently truncate.
 * RX buffered bytes are discarded on successful close. Native cleanup
 * failure retains claims and requires recovery/reboot. */
esp_err_t eg_uart_close(eg_uart_t *uart);

/* Read up to 128 bytes. Wait for the first byte only, then consume currently
 * available bytes without a further wait. 0 ms polls; 1..1000 ms is a
 * tick-based wait, not a hard deadline. ESP_ERR_TIMEOUT means no bytes.
 * *received is always set when non-NULL, including partial data on failure. */
esp_err_t eg_uart_read(eg_uart_t *uart, uint8_t *data, size_t capacity,
                       size_t *received, unsigned timeout_ms);

/* Write up to 128 bytes to immediately available TX FIFO space. ESP_OK
 * reports the accepted count (possibly zero); no wait, retry or TX ring.
 * Accepted bytes may still be on the wire after return; caller data is
 * no longer needed. No other task may access this native UART driver. */
esp_err_t eg_uart_write(eg_uart_t *uart, const uint8_t *data, size_t length,
                        size_t *accepted);

/* Wait for native transmitter idle, 0..1000 ms, without sending new bytes. */
esp_err_t eg_uart_wait_tx_done(eg_uart_t *uart, unsigned timeout_ms);

#ifdef __cplusplus
}
#endif
