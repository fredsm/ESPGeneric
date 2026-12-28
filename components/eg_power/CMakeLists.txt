# Explicit raw sleep is intentionally unavailable to mixed compositions until
# peer-manager admission and resume are implemented. Do not retain the SDK
# sleep-entry machinery in builds which cannot enter it.
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
list(LENGTH EG_SELECTED_COMPONENTS eg_selected_count)
idf_component_register(SRCS "eg_power.c" "eg_power_sleep.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events eg_resources esp_common
    PRIV_REQUIRES eg_system eg_board esp_pm esp_hw_support esp_driver_gpio)
if(eg_selected_count EQUAL 1)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_POWER_EXPLICIT_SLEEP=1)
endif()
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
