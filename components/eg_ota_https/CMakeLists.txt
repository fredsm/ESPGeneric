idf_component_register(SRCS "eg_ota_https.c" INCLUDE_DIRS "include"
    REQUIRES eg_ota eg_network PRIV_REQUIRES esp_http_client esp_timer lwip eg_events)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_https_download")
