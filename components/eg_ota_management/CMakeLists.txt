idf_component_register(SRCS "eg_ota_management.c" INCLUDE_DIRS "include" REQUIRES eg_ota_activation eg_management eg_lifecycle)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_manage_restart_ready")
