idf_component_register(SRCS "eg_ds3231.c" INCLUDE_DIRS "include" REQUIRES eg_peripherals eg_i2c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ds3231_open" "-u eg_ds3231_read" "-u eg_ds3231_close")
