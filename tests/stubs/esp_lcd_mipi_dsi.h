#pragma once
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include <stdint.h>
#define LCD_COLOR_PIXEL_FORMAT_RGB565 1
typedef struct bus_stub *esp_lcd_dsi_bus_handle_t;
typedef struct {int bus_id;uint8_t num_data_lanes;uint32_t lane_bit_rate_mbps;} esp_lcd_dsi_bus_config_t;
typedef struct {uint8_t virtual_channel;int lcd_cmd_bits,lcd_param_bits;} esp_lcd_dbi_io_config_t;
typedef struct {
    uint8_t virtual_channel,num_fbs;uint32_t dpi_clock_freq_mhz;int pixel_format;
    struct {uint32_t h_size,v_size,hsync_pulse_width,hsync_back_porch,hsync_front_porch,
        vsync_pulse_width,vsync_back_porch,vsync_front_porch;} video_timing;
    struct {bool use_dma2d;} flags;
} esp_lcd_dpi_panel_config_t;
esp_err_t esp_lcd_new_dsi_bus(const esp_lcd_dsi_bus_config_t *c,esp_lcd_dsi_bus_handle_t *b);
esp_err_t esp_lcd_del_dsi_bus(esp_lcd_dsi_bus_handle_t b);
esp_err_t esp_lcd_new_panel_io_dbi(esp_lcd_dsi_bus_handle_t b,const esp_lcd_dbi_io_config_t *c,esp_lcd_panel_io_handle_t *io);
esp_err_t esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t b,const esp_lcd_dpi_panel_config_t *c,esp_lcd_panel_handle_t *p);
esp_err_t esp_lcd_dpi_panel_get_frame_buffer(esp_lcd_panel_handle_t p,uint32_t n,void **fb,...);
