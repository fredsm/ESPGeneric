idf_component_register(SRCS "eg_oled.c" INCLUDE_DIRS "include" REQUIRES eg_display eg_i2c eg_board)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_oled_provider")
