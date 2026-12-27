#pragma once
#include "esp_event.h"
extern const char *const ESP_HOSTED_EVENT;
enum {ESP_HOSTED_EVENT_TRANSPORT_FAILURE,ESP_HOSTED_EVENT_TRANSPORT_DOWN};
int esp_hosted_init(void);
int esp_hosted_connect_to_slave(void);
int esp_hosted_deinit(void);
