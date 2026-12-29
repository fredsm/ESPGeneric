idf_component_register(SRCS "eg_management_api.c" INCLUDE_DIRS "include" REQUIRES eg_management)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_management_api_decode" "-u eg_management_api_encode")
