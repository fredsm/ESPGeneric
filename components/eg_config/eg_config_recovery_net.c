#include "eg_config_firmware_url.h"
#include "nvs.h"
#include "nvs_flash.h"
#define PART "eg_config"
#define NS "eg_rec"
static const char *key(bool wifi){return wifi?"net_wifi_v1":"net_req_v1";}
static size_t bytes(bool wifi){return wifi?97u:373u;}
static esp_err_t finish(esp_err_t e){esp_err_t cleanup=nvs_flash_deinit_partition(PART);return cleanup?cleanup:e;}
esp_err_t eg_config_recovery_net_read(bool wifi,void *data,size_t size)
{
    if(!data||size!=bytes(wifi))return ESP_ERR_INVALID_ARG;
    esp_err_t e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;e=nvs_open_from_partition(PART,NS,NVS_READONLY,&h);
    if(!e){size_t n=size;e=nvs_get_blob(h,key(wifi),data,&n);nvs_close(h);if(!e&&n!=size)e=ESP_ERR_INVALID_SIZE;}
    return finish(e==ESP_ERR_NVS_NOT_FOUND?ESP_ERR_NOT_FOUND:e);
}
static esp_err_t mutate(const eg_config_state_t *state,bool wifi,const void *data,size_t size)
{
    if(!state||!eg_config_writable(state)||eg_config_safe_requested(state))return ESP_ERR_INVALID_STATE;
    if(data&&size!=bytes(wifi))return ESP_ERR_INVALID_ARG;
    esp_err_t e=nvs_flash_init_partition(PART);if(e)return e;
    nvs_handle_t h;e=nvs_open_from_partition(PART,NS,NVS_READWRITE,&h);
    if(!e){e=data?nvs_set_blob(h,key(wifi),data,size):nvs_erase_key(h,key(wifi));
        if(!data&&e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
        if(!e)e=nvs_commit(h);
        nvs_close(h);}
    return finish(e);
}
esp_err_t eg_config_recovery_net_write(const eg_config_state_t *state,bool wifi,const void *data,size_t size)
{return data?mutate(state,wifi,data,size):ESP_ERR_INVALID_ARG;}
esp_err_t eg_config_recovery_net_clear(const eg_config_state_t *state,bool wifi)
{return mutate(state,wifi,NULL,0);}
