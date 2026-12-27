idf_component_register(SRCS "../eg_ethernet_common/eg_ethernet.c"
    INCLUDE_DIRS "../eg_ethernet_common/include"
    REQUIRES eg_network eg_resources eg_board
    PRIV_REQUIRES esp_eth esp_event esp_timer esp_driver_gpio esp_hw_support esp_driver_spi)
target_compile_definitions(${COMPONENT_LIB} PRIVATE EG_ETH_SPI=1)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_eth_spi_provider")
