#pragma once
#include "esp_err.h"
typedef struct ldo_stub *esp_ldo_channel_handle_t;
typedef struct {int chan_id,voltage_mv;} esp_ldo_channel_config_t;
esp_err_t esp_ldo_acquire_channel(const esp_ldo_channel_config_t *c,esp_ldo_channel_handle_t *h);
esp_err_t esp_ldo_release_channel(esp_ldo_channel_handle_t h);
