idf_component_register(SRCS "eg_peripheral_power.c" INCLUDE_DIRS "include" REQUIRES eg_power eg_peripherals)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_peripheral_power_blockers")
