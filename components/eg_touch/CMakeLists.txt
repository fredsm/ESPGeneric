idf_component_register(SRCS "eg_touch.c" "eg_touch_transform.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common eg_board)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_touch_init" "-u eg_touch_start" "-u eg_touch_poll" "-u eg_touch_status" "-u eg_touch_stop" "-u eg_touch_shutdown")
