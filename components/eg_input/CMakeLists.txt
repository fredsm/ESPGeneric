idf_component_register(SRCS "eg_input.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_input_init" "-u eg_input_submit" "-u eg_input_take" "-u eg_input_status" "-u eg_input_shutdown")
