idf_component_register(SRCS "eg_uart.c" INCLUDE_DIRS "include"
    REQUIRES eg_driver
    PRIV_REQUIRES esp_driver_uart esp_driver_gpio)
# Make the callable transport visible only in selected builds.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_uart_open" "-u eg_uart_close" "-u eg_uart_read"
    "-u eg_uart_write" "-u eg_uart_wait_tx_done")
