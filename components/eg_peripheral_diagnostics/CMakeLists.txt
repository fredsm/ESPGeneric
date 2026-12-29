idf_component_register(SRCS "eg_peripheral_diagnostics.c" INCLUDE_DIRS "include" REQUIRES eg_peripherals)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_peripheral_diagnostics" "-u eg_peripheral_device_diagnostics")
