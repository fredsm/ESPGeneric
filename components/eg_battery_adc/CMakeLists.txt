idf_component_register(SRCS "eg_battery_adc.c" INCLUDE_DIRS "include"
    REQUIRES eg_battery eg_resources
    PRIV_REQUIRES eg_board esp_adc esp_driver_gpio)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_battery_adc_provider")
