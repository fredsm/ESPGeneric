idf_component_register(SRCS "eg_vault.c" INCLUDE_DIRS "include" REQUIRES eg_lock)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_vault_use")
