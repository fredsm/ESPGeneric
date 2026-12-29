idf_component_register(SRCS "eg_ota_local.c" INCLUDE_DIRS "include" REQUIRES eg_ota_stream eg_storage)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_ota_local_install")
