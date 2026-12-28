idf_component_register(SRCS "eg_battery.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common
    PRIV_REQUIRES eg_system)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_battery_init" "-u eg_battery_refresh" "-u eg_battery_status"
    "-u eg_battery_cleanup" "-u eg_battery_sleep_quiescent" "-u eg_battery_shutdown")
