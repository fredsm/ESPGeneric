idf_component_register(SRCS "eg_rotary.c" INCLUDE_DIRS "include" REQUIRES eg_input eg_gpio eg_board)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_rotary_init" "-u eg_rotary_start" "-u eg_rotary_poll" "-u eg_rotary_stop" "-u eg_rotary_shutdown")
