#include "eg_config_firmware_url.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <string.h>
#define PART "eg_config"
#define NS "firmware"
#define KEY "url_v1"
static esp_err_t finish(esp_err_t e)
{
    esp_err_t cleanup=nvs_flash_deinit_partition(PART);
    return cleanup?cleanup:e;
}
esp_err_t eg_config_firmware_url_read(char url[EG_FIRMWARE_URL_MAX+1])
{
    if(!url)return ESP_ERR_INVALID_ARG;
    url[0]=0;
    esp_err_t e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;
    e=nvs_open_from_partition(PART,NS,NVS_READONLY,&h);
    if(!e){
        size_t n=EG_FIRMWARE_URL_MAX+1;
        e=nvs_get_str(h,KEY,url,&n);
        nvs_close(h);
        if(!e&&(!n||n>EG_FIRMWARE_URL_MAX+1||url[n-1]||memchr(url,0,n-1)))e=ESP_ERR_INVALID_SIZE;
    }
    e=finish(e==ESP_ERR_NVS_NOT_FOUND?ESP_OK:e);
    if(e)url[0]=0;
    return e;
}
esp_err_t eg_config_firmware_url_write(const eg_config_state_t *state,const char *url)
{
    if(!state||!url||!eg_config_writable(state)||eg_config_safe_requested(state))return ESP_ERR_INVALID_STATE;
    size_t n=0;while(n<=EG_FIRMWARE_URL_MAX&&url[n])++n;
    if(n>EG_FIRMWARE_URL_MAX)return ESP_ERR_INVALID_SIZE;
    char old[EG_FIRMWARE_URL_MAX+1];
    esp_err_t e=eg_config_firmware_url_read(old);
    if(e)return e;
    if(!strcmp(old,url))return ESP_OK;
    e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;
    e=nvs_open_from_partition(PART,NS,NVS_READWRITE,&h);
    if(!e){e=nvs_set_str(h,KEY,url);if(!e)e=nvs_commit(h);nvs_close(h);}
    return finish(e);
}
esp_err_t eg_config_firmware_checkpoint_read(void *wire,size_t *size)
{
    if(!wire||!size)return ESP_ERR_INVALID_ARG;
    esp_err_t e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;
    e=nvs_open_from_partition(PART,"eg_rec",NVS_READONLY,&h);
    if(!e){e=nvs_get_blob(h,"checkpoint",wire,size);nvs_close(h);}
    return finish(e);
}

/* Distinct versioned key; malformed records cannot authorize acceptance. */
esp_err_t eg_config_firmware_auto_read(bool *enabled)
{
    if(!enabled)return ESP_ERR_INVALID_ARG;
    *enabled=false;
    esp_err_t e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;char value[2]={0};size_t n=sizeof(value);
    e=nvs_open_from_partition(PART,NS,NVS_READONLY,&h);
    if(!e){e=nvs_get_str(h,"auto_v1",value,&n);nvs_close(h);}
    bool on=false;
    if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
    else if(!e){if(n!=2||value[1]||(value[0]!='0'&&value[0]!='1'))e=ESP_ERR_INVALID_STATE;else on=value[0]=='1';}
    e=finish(e);if(!e)*enabled=on;return e;
}
esp_err_t eg_config_firmware_auto_write(const eg_config_state_t *state,bool enabled)
{
    if(!state||!eg_config_writable(state)||eg_config_safe_requested(state))return ESP_ERR_INVALID_STATE;
    bool old;esp_err_t e=eg_config_firmware_auto_read(&old);if(e||old==enabled)return e;
    e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;e=nvs_open_from_partition(PART,NS,NVS_READWRITE,&h);
    if(!e){e=nvs_set_str(h,"auto_v1",enabled?"1":"0");if(!e)e=nvs_commit(h);nvs_close(h);}
    return finish(e);
}
