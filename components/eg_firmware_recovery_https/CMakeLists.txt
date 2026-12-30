idf_component_register(SRCS "recovery_request.c" INCLUDE_DIRS "include")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_rec_request_valid")
