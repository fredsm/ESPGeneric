idf_component_register(SRCS "eg_lcd_rgb.c" INCLUDE_DIRS "include"
    REQUIRES eg_scanout PRIV_REQUIRES esp_lcd esp_driver_gpio esp_hw_support freertos)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_lcd_rgb_provider")
