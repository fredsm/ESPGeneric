#pragma once
#include "esp_http_client.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    esp_http_client_handle_t client;
    esp_netif_t *iface;
    int64_t start;
    uint32_t ip;
    struct ifreq ifname;
    bool length_seen,bad_header,encoding_seen;
} eg_rec_http_t;
esp_err_t eg_rec_http_open(eg_rec_http_t *,esp_netif_t *,const char *url,const char *ca,size_t ca_size,uint32_t expected);
esp_err_t eg_rec_http_read(void *,void *,size_t);
esp_err_t eg_rec_http_complete(eg_rec_http_t *);
esp_err_t eg_rec_http_close(eg_rec_http_t *);
