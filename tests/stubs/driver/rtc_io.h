#pragma once
#include "esp_err.h"
#include "driver/gpio.h"
esp_err_t rtc_gpio_hold_dis(gpio_num_t pin);
esp_err_t rtc_gpio_deinit(gpio_num_t pin);
