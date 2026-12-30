#pragma once
#include "eg_config.h"
#include <stddef.h>
#include "esp_err.h"
#define EG_FIRMWARE_URL_MAX 220u
/* Empty value is an explicit unset; errors never silently fall back. */
esp_err_t eg_config_firmware_url_read(char url[EG_FIRMWARE_URL_MAX+1]);
esp_err_t eg_config_firmware_url_write(const eg_config_state_t *,const char *url);
esp_err_t eg_config_firmware_checkpoint_read(void *wire,size_t *size);
/* Optional automatic acceptance policy; absent means manual. */
esp_err_t eg_config_firmware_auto_read(bool *enabled);
esp_err_t eg_config_firmware_auto_write(const eg_config_state_t *,bool enabled);

/* Network-recovery records: explicit local owner, separate from normal network settings. */
esp_err_t eg_config_recovery_net_read(bool wifi,void *data,size_t size);
esp_err_t eg_config_recovery_net_write(const eg_config_state_t *,bool wifi,const void *data,size_t size);
esp_err_t eg_config_recovery_net_clear(const eg_config_state_t *,bool wifi);
