idf_component_register(SRCS "access.cpp" INCLUDE_DIRS "include")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_panel_access")
