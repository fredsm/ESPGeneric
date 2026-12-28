idf_component_register(SRCS "eg_onewire.c" INCLUDE_DIRS "include" REQUIRES eg_driver esp_driver_gpio esp_timer esp_rom freertos)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_onewire_open" "-u eg_onewire_reset" "-u eg_onewire_write" "-u eg_onewire_read" "-u eg_onewire_read_bit" "-u eg_onewire_crc8" "-u eg_onewire_close")
