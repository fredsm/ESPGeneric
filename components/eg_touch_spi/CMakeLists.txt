idf_component_register(SRCS "eg_touch_spi.c" INCLUDE_DIRS "include" REQUIRES eg_touch eg_spi eg_board)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_touch_spi_provider")
