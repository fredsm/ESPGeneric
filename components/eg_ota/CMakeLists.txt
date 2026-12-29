idf_component_register(SRCS "eg_ota.c" "eg_ota_manifest.c" "eg_ota_crypto.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "${CMAKE_BINARY_DIR}/generated/composition"
    REQUIRES eg_capabilities eg_board mbedtls PRIV_REQUIRES app_update spi_flash esp_app_format bootloader_support)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_init" "-u eg_ota_shutdown"
    "-u eg_ota_status" "-u eg_ota_identity" "-u eg_ota_compatible"
    "-u eg_ota_manifest_check" "-u eg_ota_begin" "-u eg_ota_write" "-u eg_ota_finish" "-u eg_ota_cancel" "-u eg_ota_progress")
