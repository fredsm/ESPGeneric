#pragma once
#include <stddef.h>
#include "esp_err.h"
typedef struct io_stub *esp_lcd_panel_io_handle_t;
esp_err_t esp_lcd_panel_io_tx_param(esp_lcd_panel_io_handle_t io,int cmd,const void *data,size_t n);
esp_err_t esp_lcd_panel_io_del(esp_lcd_panel_io_handle_t io);
