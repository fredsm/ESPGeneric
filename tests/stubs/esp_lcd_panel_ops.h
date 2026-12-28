#pragma once
#include <stdbool.h>
#include "esp_err.h"
typedef struct panel_stub *esp_lcd_panel_handle_t;
esp_err_t esp_lcd_panel_init(esp_lcd_panel_handle_t p);
esp_err_t esp_lcd_panel_reset(esp_lcd_panel_handle_t p);
esp_err_t esp_lcd_panel_del(esp_lcd_panel_handle_t p);
esp_err_t esp_lcd_panel_disp_on_off(esp_lcd_panel_handle_t p,bool on);
