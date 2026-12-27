idf_component_register(SRCS "eg_gpio.c" INCLUDE_DIRS "include"
    REQUIRES eg_driver
    PRIV_REQUIRES esp_driver_gpio)
# Explicitly selected driver exposes its callable API even when no physical
# device is opened by app_main. Unselected builds omit the entire component.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u eg_gpio_open" "-u eg_gpio_close" "-u eg_gpio_read" "-u eg_gpio_write")
