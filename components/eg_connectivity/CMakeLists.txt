idf_component_register(SRCS "eg_connectivity.c" INCLUDE_DIRS "include"
    REQUIRES eg_capabilities eg_events esp_common)
# Selected contract exposes the public API even without a provider.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_conn_native_board_mask"
    "-u eg_conn_default_policy"
    "-u eg_conn_init"
    "-u eg_conn_set_policy"
    "-u eg_conn_set_mode"
    "-u eg_conn_request"
    "-u eg_conn_release"
    "-u eg_conn_status"
    "-u eg_conn_diagnostic"
    "-u eg_conn_report"
    "-u eg_conn_shutdown")
