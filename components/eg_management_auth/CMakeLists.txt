idf_component_register(SRCS "eg_management_auth.c" INCLUDE_DIRS "include" REQUIRES eg_management_api eg_config PRIV_REQUIRES mbedtls)
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_management_auth_init" "-u eg_management_auth_stop"
    "-u eg_management_auth_provision" "-u eg_management_auth_revoke"
    "-u eg_management_auth_execute")
