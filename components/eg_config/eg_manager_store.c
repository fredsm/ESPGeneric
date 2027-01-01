#include "eg_manager_store.h"
#include "nvs.h"
#include "nvs_flash.h"

/* One versioned blob per manager scope. Never erase or repair on load. */
int32_t eg_manager_store(unsigned key,bool write,void *data,size_t bytes)
{
    static const char *const keys[]={"layout","choices","keys","profiles","package","bootlog","gps"};
    if(key>=sizeof(keys)/sizeof(keys[0]) || !data || !bytes || bytes>320)return ESP_ERR_INVALID_ARG;
    esp_err_t e=nvs_flash_init_partition("eg_config");
    if(e)return e;
    nvs_handle_t h;
    e=nvs_open_from_partition("eg_config","manager",write?NVS_READWRITE:NVS_READONLY,&h);
    if(!e){
        if(write){
            e=nvs_set_blob(h,keys[key],data,bytes);
            if(!e)e=nvs_commit(h);
        }else{
            size_t n=bytes;
            e=nvs_get_blob(h,keys[key],data,&n);
            if(!e && n!=bytes)e=ESP_ERR_INVALID_SIZE;
        }
        nvs_close(h);
    }
    esp_err_t cleanup=nvs_flash_deinit_partition("eg_config");
    if(cleanup)return cleanup;
    return e==ESP_ERR_NVS_NOT_FOUND?ESP_ERR_NOT_FOUND:e;
}
