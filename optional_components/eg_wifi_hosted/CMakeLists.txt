idf_component_register(SRCS "../../components/eg_wifi_native/eg_wifi_native.c"
    INCLUDE_DIRS "../../components/eg_wifi_native/include"
    REQUIRES eg_network esp_wifi_remote esp_hosted esp_event eg_board
    PRIV_REQUIRES esp_timer eg_resources)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_hosted_wifi_provider"
    "-u eg_wifi_connect"
    "-u eg_wifi_disconnect"
    "-u eg_wifi_scan_begin"
    "-u eg_wifi_scan_cancel"
    "-u eg_wifi_pump"
    "-u eg_wifi_status"
    "-u eg_wifi_scan_status"
    "-u eg_wifi_ap_info"
    "-u eg_wifi_profile_set"
    "-u eg_wifi_profile_clear"
    "-u eg_wifi_profile_connect"
    "-u eg_wifi_profile_request")
target_compile_definitions(${COMPONENT_LIB} PUBLIC EG_WIFI_HOSTED=1)
