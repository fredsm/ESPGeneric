#include "eg_ota_single.h"
#include "single_layout.h"
#include "esp_app_desc.h"
#include <string.h>

esp_err_t eg_ota_single_select_recovery(void)
{
    const esp_partition_t *recovery,*app;
    if(!eg_single_layout(&recovery,&app)||!eg_single_is(esp_ota_get_running_partition(),app)||
       !eg_single_is(esp_ota_get_boot_partition(),app))return ESP_ERR_INVALID_STATE;
    esp_app_desc_t desc;
    esp_err_t e=esp_ota_get_partition_description(recovery,&desc);
    if(e)return e;
    if(strncmp(desc.project_name,"eg-recovery",sizeof(desc.project_name)))return ESP_ERR_INVALID_VERSION;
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
    if(state==ESP_OTA_IMG_VALID)return ESP_OK;
    if(state!=ESP_OTA_IMG_PENDING_VERIFY)return ESP_ERR_INVALID_STATE;
    return esp_ota_mark_app_valid_cancel_rollback();
}
