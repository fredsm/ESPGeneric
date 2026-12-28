idf_component_register(SRCS "eg_display.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_display_init" "-u eg_display_start" "-u eg_display_write" "-u eg_display_stop" "-u eg_display_status" "-u eg_display_shutdown")
