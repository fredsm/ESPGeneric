idf_component_register(SRCS "eg_ui_input.c" INCLUDE_DIRS "include" REQUIRES eg_ui eg_input)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ui_input_init" "-u eg_ui_input_start" "-u eg_ui_input_stop" "-u eg_ui_input_shutdown" "-u eg_ui_input_pump" "-u eg_ui_input_focus")
