idf_component_register(SRCS "eg_firmware.c" INCLUDE_DIRS "include" REQUIRES eg_lifecycle)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_firmware_status" "-u eg_firmware_health"
    "-u eg_firmware_activate" "-u eg_firmware_accept" "-u eg_firmware_reject" "-u eg_firmware_restart_ready")
