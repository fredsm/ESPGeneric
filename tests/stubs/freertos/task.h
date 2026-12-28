#pragma once
#include "freertos/FreeRTOS.h"
#ifndef pdMS_TO_TICKS
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#endif
void vTaskDelay(TickType_t ticks);
