idf_component_register(SRCS "eg_system_info.c" INCLUDE_DIRS "include" REQUIRES eg_management eg_system eg_board eg_platform eg_memory esp_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_system_identity"
    "-u eg_system_health"
)
