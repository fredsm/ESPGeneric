#pragma once
#include "eg_web_panel.h"
typedef struct {
    eg_server_t *server;
    eg_management_t *management;
    eg_management_auth_t *auth;
    const eg_config_state_t *config;
    eg_https_t *https; /* allocation followed by exact certificate/key bytes */
    uint16_t cert_len,key_len,cert_used,key_used;
    uint8_t token[EG_AUTH_TOKEN_BYTES],token_parts;
    bool started,tool_granted;
} eg_panel_console_t;
/* Physical trusted console only. Non-panel commands pass through unchanged.
 * No secret echo; session buffers are wiped and freed after confirmed stop. */
bool eg_panel_console_line(char *,eg_panel_console_t *);
uint32_t eg_panel_console_wait(eg_panel_console_t *);
esp_err_t eg_panel_console_close(eg_panel_console_t *);
