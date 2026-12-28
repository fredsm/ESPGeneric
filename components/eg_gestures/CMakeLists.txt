idf_component_register(SRCS "eg_gestures.c" INCLUDE_DIRS "include" REQUIRES eg_input eg_touch)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_gestures_init" "-u eg_gestures_poll" "-u eg_gestures_cancel" "-u eg_gestures_shutdown")
