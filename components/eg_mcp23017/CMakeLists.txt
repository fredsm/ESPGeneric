idf_component_register(SRCS "eg_mcp23017.c" INCLUDE_DIRS "include" REQUIRES eg_peripherals eg_i2c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_mcp23017_open" "-u eg_mcp23017_claim" "-u eg_mcp23017_read" "-u eg_mcp23017_write" "-u eg_mcp23017_release" "-u eg_mcp23017_close")
