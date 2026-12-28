#pragma once
#include "freertos/FreeRTOS.h"
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define pdTRUE 1
uint32_t ulTaskNotifyTake(int clear, TickType_t ticks);
