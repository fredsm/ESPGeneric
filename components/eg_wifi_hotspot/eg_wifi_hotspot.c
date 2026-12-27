#include "eg_wifi_hotspot.h"
#if !CONFIG_ESP_WIFI_SOFTAP_SUPPORT
#error "Hotspot selection requires SDK SoftAP support"
#endif
esp_err_t eg_hotspot_start(eg_wifi_t *w,unsigned owner_id,const uint8_t *ssid,size_t ssid_len,
    const char *password,size_t password_len,uint8_t channel,uint8_t clients)
{
    return eg_wifi_hotspot_start(w,owner_id,ssid,ssid_len,password,password_len,channel,clients);
}
