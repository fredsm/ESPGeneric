idf_component_register(SRCS "recovery_main.c" "recovery_policy.c" "../../components/eg_ota/eg_ota_crypto.c"
    PRIV_INCLUDE_DIRS "." "${EG_RECOVERY_INPUT}" "../../components/eg_ota"
    PRIV_REQUIRES app_update esp_partition esp_app_format bootloader_support esp_driver_uart nvs_flash mbedtls esp_system)
# The existing crypto backend is compiled with the generated deployment key.
include("${EG_RECOVERY_INPUT}/trust.cmake")
target_compile_definitions(${COMPONENT_LIB} PRIVATE CONFIG_EG_OTA_TRUST_KEY_HEX="${EG_RECOVERY_KEY}")
