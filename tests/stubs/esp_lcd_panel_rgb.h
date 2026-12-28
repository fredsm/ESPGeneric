#pragma once
#include "esp_lcd_panel_ops.h"
#include <stddef.h>
#include <stdint.h>
#define LCD_CLK_SRC_DEFAULT 1
typedef struct {
    int clk_src;size_t data_width,bits_per_pixel,num_fbs,bounce_buffer_size_px;
    int pclk_gpio_num,hsync_gpio_num,vsync_gpio_num,de_gpio_num,disp_gpio_num,data_gpio_nums[16];
    struct {
        uint32_t pclk_hz,h_res,v_res,hsync_pulse_width,hsync_back_porch,hsync_front_porch,
            vsync_pulse_width,vsync_back_porch,vsync_front_porch;
        struct {bool hsync_idle_low,vsync_idle_low,de_idle_high,pclk_active_neg,pclk_idle_high;} flags;
    } timings;
    struct {bool fb_in_psram,disp_active_low;} flags;
} esp_lcd_rgb_panel_config_t;
esp_err_t esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t *c,esp_lcd_panel_handle_t *p);
esp_err_t esp_lcd_rgb_panel_get_frame_buffer(esp_lcd_panel_handle_t p,uint32_t n,void **fb,...);
