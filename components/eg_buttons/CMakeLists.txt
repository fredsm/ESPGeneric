idf_component_register(SRCS "eg_buttons.c" INCLUDE_DIRS "include" REQUIRES eg_input eg_gpio eg_board)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_buttons_init" "-u eg_buttons_start" "-u eg_buttons_poll" "-u eg_buttons_stop" "-u eg_buttons_shutdown")
