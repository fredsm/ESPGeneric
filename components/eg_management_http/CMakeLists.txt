idf_component_register(SRCS "eg_server.c" "eg_http_native.c" INCLUDE_DIRS "include"
    REQUIRES eg_network esp_http_server PRIV_REQUIRES lwip)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_server_init" "-u eg_server_http_start" "-u eg_server_start"
    "-u eg_server_pump" "-u eg_server_stop" "-u eg_server_sleep_quiescent")
