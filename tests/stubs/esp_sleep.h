#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/rtc_io.h"
typedef enum { ESP_SLEEP_WAKEUP_UNDEFINED, ESP_SLEEP_WAKEUP_ALL, ESP_SLEEP_WAKEUP_TIMER,
               ESP_SLEEP_WAKEUP_EXT1, ESP_SLEEP_WAKEUP_OTHER } esp_sleep_wakeup_cause_t;
typedef enum { ESP_EXT1_WAKEUP_ANY_LOW, ESP_EXT1_WAKEUP_ANY_HIGH } esp_sleep_ext1_wakeup_mode_t;
typedef esp_sleep_wakeup_cause_t esp_sleep_source_t;
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t duration);
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t source);
esp_err_t esp_sleep_enable_ext1_wakeup_io(uint64_t mask,esp_sleep_ext1_wakeup_mode_t mode);
esp_err_t esp_sleep_disable_ext1_wakeup_io(uint64_t mask);
bool esp_sleep_is_valid_wakeup_gpio(gpio_num_t pin);
esp_err_t esp_light_sleep_start(void);
esp_err_t esp_deep_sleep_try_to_start(void);
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause(void);
uint64_t esp_sleep_get_ext1_wakeup_status(void);
