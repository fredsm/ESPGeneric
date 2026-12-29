#include "eg_config_automation_blob.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PARTITION "eg_config"
#define NAMESPACE "automation"
#define KEY "rules"

eg_config_status_t eg_config_automation_blob_read(uint8_t *wire,size_t *size,int32_t *error)
{
    *error=nvs_flash_init_partition(PARTITION);
    if(*error)return EG_CONFIG_UNAVAILABLE;
    nvs_handle_t handle;
    *error=nvs_open_from_partition(PARTITION,NAMESPACE,NVS_READONLY,&handle);
    if(!*error){
        *error=nvs_get_blob(handle,KEY,wire,size);
        nvs_close(handle);
    }
    esp_err_t cleanup=nvs_flash_deinit_partition(PARTITION);
    if(cleanup){*error=cleanup;return EG_CONFIG_UNAVAILABLE;}
    if(*error==ESP_ERR_NVS_NOT_FOUND){*error=0;*size=0;return EG_CONFIG_DEFAULTS;}
    if(*error==ESP_ERR_NVS_INVALID_LENGTH||*error==ESP_ERR_NVS_TYPE_MISMATCH)return EG_CONFIG_INVALID;
    return *error?EG_CONFIG_UNAVAILABLE:EG_CONFIG_LOADED;
}
int32_t eg_config_automation_blob_write(const uint8_t *wire,size_t size)
{
    esp_err_t e=nvs_flash_init_partition(PARTITION);
    if(e)return e;
    nvs_handle_t handle;
    e=nvs_open_from_partition(PARTITION,NAMESPACE,NVS_READWRITE,&handle);
    if(!e){
        e=nvs_set_blob(handle,KEY,wire,size);
        if(!e)e=nvs_commit(handle);
        nvs_close(handle);
    }
    esp_err_t cleanup=nvs_flash_deinit_partition(PARTITION);
    return e?e:cleanup;
}
