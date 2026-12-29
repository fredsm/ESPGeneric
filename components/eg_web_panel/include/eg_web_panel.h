#pragma once
#include "eg_management_https.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Same owner, lease and credential policy as HTTPS; no automatic enable.
 * Immutable borrowed identity until confirmed stop. No display or console
 * dependency. The page itself contains no credentials or device data. */
esp_err_t eg_web_panel_start(eg_server_t *,eg_https_t *,unsigned kind,uint16_t port,
    eg_management_t *,eg_management_auth_t *,const eg_https_identity_t *);
#ifdef __cplusplus
}
#endif
