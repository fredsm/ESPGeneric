idf_component_register(SRCS "eg_i2c.c" INCLUDE_DIRS "include"
    REQUIRES eg_driver
    PRIV_REQUIRES esp_driver_i2c)
# Explicit selection exports the API, even on compile-only generic boards.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_i2c_bus_open" "-u eg_i2c_bus_close"
    "-u eg_i2c_device_open" "-u eg_i2c_device_close"
    "-u eg_i2c_write" "-u eg_i2c_read" "-u eg_i2c_write_read")
