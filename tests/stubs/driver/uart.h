#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
esp_err_t uart_driver_install(int port, int rx, int tx, int queues, void *queue, int flags);
int uart_read_bytes(int port, void *buffer, uint32_t length, TickType_t wait);
esp_err_t uart_driver_delete(int port);

#include <stdbool.h>
typedef int uart_port_t;
#define UART_PIN_NO_CHANGE (-1)
#define pdMS_TO_TICKS(ms) ((TickType_t)((ms) / 10))
typedef enum { UART_DATA_8_BITS=3 } uart_word_length_t;
typedef enum { UART_PARITY_DISABLE=0 } uart_parity_t;
typedef enum { UART_STOP_BITS_1=1 } uart_stop_bits_t;
typedef enum { UART_HW_FLOWCTRL_DISABLE=0 } uart_hw_flowcontrol_t;
typedef enum { UART_SCLK_DEFAULT=1 } uart_sclk_t;
typedef enum { UART_MODE_UART=0 } uart_mode_t;
typedef struct {
    int baud_rate;
    uart_word_length_t data_bits;
    uart_parity_t parity;
    uart_stop_bits_t stop_bits;
    uart_hw_flowcontrol_t flow_ctrl;
    uint8_t rx_flow_ctrl_thresh;
    uart_sclk_t source_clk;
} uart_config_t;
bool uart_is_driver_installed(uart_port_t port);
esp_err_t uart_param_config(uart_port_t port, const uart_config_t *config);
esp_err_t uart_set_mode(uart_port_t port, uart_mode_t mode);
esp_err_t uart_get_baudrate(uart_port_t port, uint32_t *baudrate);
esp_err_t uart_set_pin(uart_port_t port, int tx, int rx, int rts, int cts);
int uart_tx_chars(uart_port_t port, const char *buffer, uint32_t len);
esp_err_t uart_wait_tx_done(uart_port_t port, TickType_t ticks);
