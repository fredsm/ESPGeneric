idf_build_get_property(eg_build_dir BUILD_DIR)
include("${eg_build_dir}/generated/composition/selection.cmake")
idf_component_register(SRCS "eg_ota_single.c" "eg_firmware_single.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "../../recovery/main" REQUIRES app_update esp_partition eg_firmware_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_single_select_recovery" "-u eg_ota_single_accept")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_firmware_single_bind")

if("eg_firmware_recovery_https" IN_LIST EG_SELECTED_COMPONENTS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_REC_NET_LAYOUT=1)
endif()
