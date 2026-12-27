idf_component_register(SRCS "eg_wifi_native.c" INCLUDE_DIRS "include"
    REQUIRES eg_network esp_wifi esp_event
    PRIV_REQUIRES esp_timer)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_wifi_provider"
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
