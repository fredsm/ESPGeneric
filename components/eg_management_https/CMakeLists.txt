idf_component_register(SRCS "eg_https_native.c" "eg_https_exchange.c" INCLUDE_DIRS "include"
    REQUIRES eg_management_http eg_management_auth PRIV_REQUIRES esp_https_server freertos mbedtls eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_server_https_start")
