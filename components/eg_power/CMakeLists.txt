idf_component_register(SRCS "eg_power.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common
    PRIV_REQUIRES eg_system)
# The opt-in policy contract is linked even before a native backend exists.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_power_init"
    "-u eg_power_set_saving"
    "-u eg_power_request"
    "-u eg_power_release"
    "-u eg_power_activity"
    "-u eg_power_status"
    "-u eg_power_shutdown")
