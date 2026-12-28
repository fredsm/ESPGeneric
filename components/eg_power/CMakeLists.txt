idf_component_register(SRCS "eg_power.c" "eg_power_sleep.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events eg_resources esp_common
    PRIV_REQUIRES eg_system eg_board esp_pm esp_hw_support esp_driver_gpio)
# Keep the opt-in policy and native governor contract linked.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_power_init"
    "-u eg_power_set_saving"
    "-u eg_power_request"
    "-u eg_power_release"
    "-u eg_power_activity"
    "-u eg_power_status"
    "-u eg_power_shutdown"
    "-u eg_power_sleep_bind"
    "-u eg_power_sleep"
    "-u eg_power_sleep_cleanup")
