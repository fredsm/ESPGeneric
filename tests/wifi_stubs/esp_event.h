#pragma once
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include <stddef.h>
typedef const char *esp_event_base_t;
typedef void *esp_event_handler_instance_t;
typedef void (*esp_event_handler_t)(void *,esp_event_base_t,int32_t,void *);
#define ESP_EVENT_DEFINE_BASE(name) const char *name=#name
#define ESP_EVENT_ANY_ID (-1)
extern esp_event_base_t WIFI_EVENT,IP_EVENT;
esp_err_t esp_event_handler_instance_register(esp_event_base_t,int32_t,esp_event_handler_t,void *,esp_event_handler_instance_t *);
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t,int32_t,esp_event_handler_instance_t);
esp_err_t esp_event_post(esp_event_base_t,int32_t,const void *,size_t,TickType_t);
