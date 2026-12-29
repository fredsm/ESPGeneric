idf_component_register(SRCS "eg_ota.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "${CMAKE_BINARY_DIR}/generated/composition"
    REQUIRES eg_capabilities eg_board PRIV_REQUIRES app_update spi_flash esp_app_format)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_init" "-u eg_ota_shutdown"
    "-u eg_ota_status" "-u eg_ota_identity" "-u eg_ota_compatible")
