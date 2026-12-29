idf_component_register(SRCS "eg_ota_single.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "../../recovery/main" REQUIRES app_update esp_partition)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_single_select_recovery" "-u eg_ota_single_accept")
