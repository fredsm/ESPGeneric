idf_component_register(SRCS "eg_system_diagnostics.c" INCLUDE_DIRS "include" REQUIRES eg_management eg_lifecycle eg_resources eg_config esp_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_system_diagnostics"
    "-u eg_system_manager_diagnostic"
)
