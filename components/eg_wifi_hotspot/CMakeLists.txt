idf_component_register(SRCS "eg_wifi_hotspot.c" INCLUDE_DIRS "include" REQUIRES eg_wifi_native)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_hotspot_start")
