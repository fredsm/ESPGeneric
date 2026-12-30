idf_component_register(SRCS "eg_firmware_sd.c" INCLUDE_DIRS "include" REQUIRES eg_storage PRIV_REQUIRES mbedtls eg_ota_single)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_firmware_sd_stage" "-u eg_firmware_sd_verify")
