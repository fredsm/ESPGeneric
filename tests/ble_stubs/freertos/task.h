#pragma once
#include "freertos/FreeRTOS.h"
typedef void *TaskHandle_t;
#define configMAX_PRIORITIES 25
#define pdPASS 1
TaskHandle_t xTaskGetCurrentTaskHandle(void);
void xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(int clear,TickType_t wait);
int xTaskCreatePinnedToCore(void (*fn)(void*),const char *name,unsigned stack,void *arg,unsigned prio,TaskHandle_t *out,int core);
void vTaskDelete(TaskHandle_t task);
