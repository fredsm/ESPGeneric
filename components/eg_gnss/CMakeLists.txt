idf_component_register(SRCS "eg_gnss.c" INCLUDE_DIRS "include" REQUIRES eg_peripherals eg_uart)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_gnss_open" "-u eg_gnss_poll" "-u eg_gnss_snapshot" "-u eg_gnss_close")
