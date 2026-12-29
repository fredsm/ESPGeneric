#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include <sys/socket.h>
typedef struct http *esp_http_client_handle_t;
typedef enum { HTTP_EVENT_ON_HEADER } http_event_t;
typedef enum { HTTP_TRANSPORT_OVER_SSL=2 } esp_http_client_transport_t;
typedef enum { HTTP_METHOD_GET=0 } esp_http_client_method_t;
typedef struct {http_event_t event_id; void *user_data; char *header_key,*header_value;} esp_http_client_event_t;
typedef struct {
    const char *url,*cert_pem;
    size_t cert_len;
    esp_http_client_transport_t transport_type;
    esp_http_client_method_t method;
    int timeout_ms,buffer_size,buffer_size_tx;
    bool disable_auto_redirect;
    struct ifreq *if_name;
    esp_err_t (*event_handler)(esp_http_client_event_t *);
    void *user_data;
} esp_http_client_config_t;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t,const char *,const char *);
esp_err_t esp_http_client_open(esp_http_client_handle_t,int);
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t);
int64_t esp_http_client_get_content_length(esp_http_client_handle_t);
esp_http_client_transport_t esp_http_client_get_transport_type(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
bool esp_http_client_is_chunked_response(esp_http_client_handle_t);
int esp_http_client_read(esp_http_client_handle_t,char *,int);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t);
