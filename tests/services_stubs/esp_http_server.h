#pragma once
#include "esp_err.h"
#include <stddef.h>
typedef void *httpd_handle_t;
typedef struct {size_t content_len; void *user_ctx;} httpd_req_t;
typedef struct {unsigned stack_size,max_uri_handlers,max_req_hdr_len;} httpd_config_t;
enum {HTTP_GET,HTTP_POST};
typedef struct {
    const char *uri;
    int method;
    esp_err_t (*handler)(httpd_req_t *);
    void *user_ctx;
} httpd_uri_t;
esp_err_t httpd_register_uri_handler(httpd_handle_t,const httpd_uri_t *);
size_t httpd_req_get_hdr_value_len(httpd_req_t *,const char *);
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *,const char *,char *,size_t);
int httpd_req_recv(httpd_req_t *,char *,size_t);
esp_err_t httpd_resp_set_hdr(httpd_req_t *,const char *,const char *);
