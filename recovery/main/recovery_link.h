#pragma once
#include "esp_err.h"
#include "esp_netif.h"
#include "recovery_request.h"
esp_err_t eg_rec_link_start(const eg_rec_wifi_t *wifi,esp_netif_t **out);
esp_err_t eg_rec_link_stop(void);
