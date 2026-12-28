idf_component_register(SRCS "eg_reference_tools.c" INCLUDE_DIRS "include" REQUIRES eg_addons eg_memory)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_reference_tools" "-u eg_reference_addons")
