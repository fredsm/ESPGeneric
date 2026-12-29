idf_component_register(SRCS "eg_automation_store.c" INCLUDE_DIRS "include" REQUIRES eg_automation eg_config)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_automation_store_load" "-u eg_automation_store_save")
