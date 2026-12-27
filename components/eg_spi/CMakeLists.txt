idf_component_register(SRCS "eg_spi.c" INCLUDE_DIRS "include"
    REQUIRES eg_driver esp_driver_spi
    PRIV_REQUIRES esp_hw_support)
# Link the callable transport only when explicitly selected.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_spi_bus_open" "-u eg_spi_bus_close"
    "-u eg_spi_device_open" "-u eg_spi_device_close"
    "-u eg_spi_transfer" "-u eg_spi_drain")
