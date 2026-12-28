idf_component_register(SRCS "eg_lcd_spi.c" INCLUDE_DIRS "include"
    REQUIRES eg_display eg_board eg_resources
    PRIV_REQUIRES esp_driver_spi esp_driver_gpio heap freertos)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_lcd_spi_provider")
