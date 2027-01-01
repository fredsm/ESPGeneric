idf_component_register(SRCS "eg_gps.c" INCLUDE_DIRS "include" "../eg_gnss/include" "../eg_peripherals/include" REQUIRES esp_common)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_gps_poll" "-u eg_gps_feed")
