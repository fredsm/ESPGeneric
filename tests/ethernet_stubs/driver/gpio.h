#pragma once
#include "esp_err.h"
esp_err_t gpio_reset_pin(int);
esp_err_t gpio_install_isr_service(int);
void gpio_uninstall_isr_service(void);
