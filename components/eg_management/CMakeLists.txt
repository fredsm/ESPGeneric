idf_component_register(SRCS "eg_management.c" INCLUDE_DIRS "include" REQUIRES eg_capabilities eg_events esp_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_management_init"
    "-u eg_management_shutdown"
    "-u eg_management_count"
    "-u eg_management_at"
    "-u eg_management_find"
    "-u eg_management_availability"
    "-u eg_management_set_policy"
    "-u eg_management_submit"
    "-u eg_management_pump"
    "-u eg_management_query"
    "-u eg_management_cancel"
    "-u eg_management_quiescent"
    "-u eg_management_capabilities"
)
