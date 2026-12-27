#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
esp_err_t uart_driver_install(int port, int rx, int tx, int queues, void *queue, int flags);
int uart_read_bytes(int port, void *buffer, uint32_t length, TickType_t wait);
esp_err_t uart_driver_delete(int port);
