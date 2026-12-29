#pragma once
#include "esp_err.h"
#include <stddef.h>
typedef void *httpd_handle_t;
typedef struct { size_t content_len;void *user_ctx; } httpd_req_t;
typedef struct { unsigned unused; } httpd_config_t;
