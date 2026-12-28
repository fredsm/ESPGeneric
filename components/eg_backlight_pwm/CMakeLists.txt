idf_component_register(SRCS "eg_backlight_pwm.c" INCLUDE_DIRS "include" REQUIRES eg_presentation eg_resources PRIV_REQUIRES eg_driver eg_board esp_driver_gpio esp_driver_ledc)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u eg_backlight_pwm_provider")
