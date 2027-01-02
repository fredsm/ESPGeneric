# Read the same host-resolved component list during ESP-IDF's early
# dependency scan and normal component registration.
idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
if("eg_automation_dispatch" IN_LIST EG_SELECTED_COMPONENTS AND "eg_power" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND EG_SELECTED_COMPONENTS esp_timer)
endif()
if("eg_panel_studio" IN_LIST EG_SELECTED_COMPONENTS AND "eg_managers" IN_LIST EG_SELECTED_COMPONENTS)
    list(APPEND EG_SELECTED_COMPONENTS mbedtls)
endif()
idf_component_register(SRCS "app_main.c"
    PRIV_INCLUDE_DIRS "${eg_build_dir}/generated/composition"
    PRIV_REQUIRES esp_system log eg_platform eg_board eg_system eg_lifecycle eg_events eg_resources eg_driver eg_memory eg_capabilities eg_config ${EG_SELECTED_COMPONENTS})
