# Keep the native backend out of uncoordinated compositions.
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
idf_component_register(SRCS "eg_power.c" "eg_power_sleep.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events eg_resources esp_common
    PRIV_REQUIRES eg_system eg_board esp_pm esp_hw_support esp_driver_gpio esp_timer freertos)
if("eg_presentation" IN_LIST EG_SELECTED_COMPONENTS AND EG_POWER_COORDINATED_SLEEP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_POWER_PRESENTATION_COORDINATED=1)
endif()
if("eg_tools" IN_LIST EG_SELECTED_COMPONENTS AND EG_POWER_COORDINATED_SLEEP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_POWER_TOOLS_COORDINATED=1)
endif()
if("eg_peripheral_power" IN_LIST EG_SELECTED_COMPONENTS AND EG_POWER_COORDINATED_SLEEP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_POWER_PERIPHERALS_COORDINATED=1)
endif()
if("eg_automation_dispatch" IN_LIST EG_SELECTED_COMPONENTS AND EG_POWER_COORDINATED_SLEEP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_POWER_AUTOMATION_COORDINATED=1)
endif()
if(EG_POWER_COORDINATED_SLEEP)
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
    "-u eg_power_sleep_set_guard"
    "-u eg_power_sleep_blockers"
    "-u eg_power_sleep"
    "-u eg_power_sleep_cleanup"
    "-u eg_power_idle_step"
    "-u eg_power_diagnostics"
    "-u eg_power_run_idle")
