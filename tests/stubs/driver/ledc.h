#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
enum { LEDC_LOW_SPEED_MODE=0, LEDC_TIMER_0=0, LEDC_CHANNEL_0=0, LEDC_TIMER_10_BIT=10,
       LEDC_USE_XTAL_CLK=1, LEDC_INTR_DISABLE=0 };
typedef struct { int speed_mode,timer_num,duty_resolution,freq_hz,clk_cfg; bool deconfigure; } ledc_timer_config_t;
typedef struct { int gpio_num,speed_mode,channel,intr_type,timer_sel; uint32_t duty,hpoint; } ledc_channel_config_t;
esp_err_t ledc_timer_config(const ledc_timer_config_t *);
esp_err_t ledc_channel_config(const ledc_channel_config_t *);
esp_err_t ledc_timer_pause(int,int);
esp_err_t ledc_set_duty(int,int,uint32_t);
esp_err_t ledc_update_duty(int,int);
esp_err_t ledc_stop(int,int,uint32_t);
