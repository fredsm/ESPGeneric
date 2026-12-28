idf_component_register(SRCS "eg_pulse_native.c" INCLUDE_DIRS "include" REQUIRES eg_peripherals eg_driver esp_driver_gpio esp_driver_pcnt)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_pulse_native_open" "-u eg_pulse_native_read" "-u eg_pulse_native_close")
