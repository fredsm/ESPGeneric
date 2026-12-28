idf_component_register(SRCS "eg_adc_native.c" INCLUDE_DIRS "include" REQUIRES eg_peripherals eg_driver esp_adc esp_driver_gpio)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_adc_native_open" "-u eg_adc_native_read" "-u eg_adc_native_close")
