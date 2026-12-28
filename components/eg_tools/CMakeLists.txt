idf_component_register(SRCS "eg_tools.c" INCLUDE_DIRS "include" REQUIRES eg_capabilities)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_tools_init" "-u eg_tools_shutdown" "-u eg_tools_count" "-u eg_tools_at" "-u eg_tools_find" "-u eg_tools_availability")
