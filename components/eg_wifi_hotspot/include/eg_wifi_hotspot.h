#pragma once
#include "eg_wifi_native.h"
/* Explicit secure local hotspot; caller sets AUTO first and releases the
 * ordinary EG_CONN_AP lease on completion. */
esp_err_t eg_hotspot_start(eg_wifi_t *w,unsigned owner_id,const uint8_t *ssid,size_t ssid_len,
    const char *password,size_t password_len,uint8_t channel,uint8_t clients);
