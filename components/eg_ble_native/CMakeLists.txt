idf_component_register(SRCS "eg_ble_native.c" INCLUDE_DIRS "include"
    REQUIRES eg_connectivity freertos
    PRIV_REQUIRES bt esp_timer)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_ble_provider"
    "-u eg_ble_scan_begin"
    "-u eg_ble_advertise"
    "-u eg_ble_cancel"
    "-u eg_ble_pump"
    "-u eg_ble_status")
