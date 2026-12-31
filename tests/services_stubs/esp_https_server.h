#pragma once
#include "esp_http_server.h"
#include "freertos/semphr.h"
enum {HTTPD_SSL_TRANSPORT_SECURE=1};
#define HTTPD_SSL_CONFIG_DEFAULT() ((httpd_ssl_config_t){0})
typedef struct {
    httpd_config_t httpd;
    int port_secure,transport_mode,tls_handshake_timeout_ms;
    const uint8_t *servercert,*prvtkey_pem;
    size_t servercert_len,prvtkey_len;
    bool session_tickets;
} httpd_ssl_config_t;
esp_err_t httpd_ssl_start(httpd_handle_t *,const httpd_ssl_config_t *);
esp_err_t httpd_ssl_stop(httpd_handle_t);
TickType_t xTaskGetTickCount(void);
SemaphoreHandle_t xSemaphoreCreateBinary(void);
int xSemaphoreTake(SemaphoreHandle_t,TickType_t);
int xSemaphoreGive(SemaphoreHandle_t);
void vSemaphoreDelete(SemaphoreHandle_t);
