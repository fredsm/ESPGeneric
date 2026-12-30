#include "eg_ota_single.h"
#include "single_layout.h"
#include "esp_app_desc.h"
#include <string.h>
#ifdef EG_REC_SD_APP
#include "nvs.h"
#include "nvs_flash.h"
#include "recovery_sd.h"
#endif

bool eg_ota_single_sd_auto_available(void)
{
#ifdef EG_REC_SD_APP
    const esp_partition_t *recovery,*app;
    esp_app_desc_t desc;
    return eg_single_layout(&recovery,&app)&&!esp_ota_get_partition_description(recovery,&desc)&&
           !strncmp(desc.project_name,"eg-recovery",sizeof(desc.project_name))&&
           !strncmp(desc.version,"0.0.2",sizeof(desc.version));
#else
    return false;
#endif
}

#ifdef EG_REC_SD_APP
static esp_err_t disarm_sd_trial(void)
{
    esp_err_t e=nvs_flash_init_partition("eg_config");if(e)return e;
    nvs_handle_t h;e=nvs_open_from_partition("eg_config","eg_rec",NVS_READWRITE,&h);
    if(!e){
        e=nvs_erase_key(h,EG_REC_SD_TRIAL_KEY);
        if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
        else if(!e)e=nvs_commit(h);
        nvs_close(h);
    }
    esp_err_t cleanup=nvs_flash_deinit_partition("eg_config");return cleanup?cleanup:e;
}
#endif
esp_err_t eg_ota_single_select_recovery(void)
{
    const esp_partition_t *recovery,*app;
    if(!eg_single_layout(&recovery,&app)||!eg_single_is(esp_ota_get_running_partition(),app)||
       !eg_single_is(esp_ota_get_boot_partition(),app))return ESP_ERR_INVALID_STATE;
    esp_app_desc_t desc;
    esp_err_t e=esp_ota_get_partition_description(recovery,&desc);
    if(e)return e;
    if(strncmp(desc.project_name,"eg-recovery",sizeof(desc.project_name)))return ESP_ERR_INVALID_VERSION;
#ifdef EG_REC_SD_APP
    /* A deliberate recovery selection from a healthy app is not a failed
     * trial. Rejection from PENDING_VERIFY deliberately leaves the marker. */
    esp_ota_img_states_t state;
    e=esp_ota_get_state_partition(app,&state);if(e)return e;
    if(state==ESP_OTA_IMG_VALID&&!strncmp(desc.version,"0.0.2",sizeof(desc.version))){e=disarm_sd_trial();if(e)return e;}
#endif
    return esp_ota_set_boot_partition(recovery);
}
esp_err_t eg_ota_single_accept(bool healthy)
{
    const esp_partition_t *recovery,*app;
    if(!healthy||!eg_single_layout(&recovery,&app)||!eg_single_is(esp_ota_get_running_partition(),app)||
       !eg_single_is(esp_ota_get_boot_partition(),app))return ESP_ERR_INVALID_STATE;
    esp_ota_img_states_t state;
    esp_err_t e=esp_ota_get_state_partition(app,&state);
    if(e)return e;
    if(state==ESP_OTA_IMG_VALID){
#ifdef EG_REC_SD_APP
        return eg_ota_single_sd_auto_available()?disarm_sd_trial():ESP_OK;
#else
        return ESP_OK;
#endif
    }
    if(state!=ESP_OTA_IMG_PENDING_VERIFY)return ESP_ERR_INVALID_STATE;
    e=esp_ota_mark_app_valid_cancel_rollback();
#ifdef EG_REC_SD_APP
    if(!e&&eg_ota_single_sd_auto_available()){
        e=esp_ota_get_state_partition(app,&state);
        if(!e&&state!=ESP_OTA_IMG_VALID)e=ESP_ERR_INVALID_STATE;
        if(!e)e=disarm_sd_trial();
    }
#endif
    return e;
}
