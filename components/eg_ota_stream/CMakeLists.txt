idf_component_register(SRCS "eg_ota_stream.c" INCLUDE_DIRS "include" REQUIRES eg_ota PRIV_REQUIRES eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_stream_install")
