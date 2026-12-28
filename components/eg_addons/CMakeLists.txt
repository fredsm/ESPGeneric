idf_component_register(SRCS "eg_addons.c" "eg_addon_console.c" INCLUDE_DIRS "include" REQUIRES eg_tools eg_config)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_addons_init" "-u eg_addons_count" "-u eg_addons_at" "-u eg_addons_enabled" "-u eg_addons_tool_enabled" "-u eg_addons_set_enabled")
