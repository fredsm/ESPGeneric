idf_component_register(SRCS "eg_touch_i2c.c" INCLUDE_DIRS "include" REQUIRES eg_touch eg_i2c eg_board)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_touch_i2c_provider")
