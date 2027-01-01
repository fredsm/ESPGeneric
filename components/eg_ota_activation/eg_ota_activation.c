#include "eg_ota_activation.h"
#include "eg_ota_activation_internal.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include <string.h>

static bool ready(const eg_ota_t *ota)
{return ota&&ota->caps&&(ota->caps->ready&EG_CAP_OTA);}
static bool slot(const esp_partition_t *p,uint8_t id)
{
    return p&&id<=1&&p->type==ESP_PARTITION_TYPE_APP&&p->size==EG_OTA_SLOT_BYTES&&
        p->subtype==(id?ESP_PARTITION_SUBTYPE_APP_OTA_1:ESP_PARTITION_SUBTYPE_APP_OTA_0)&&
        p->address==(id?EG_LAYOUT_ALTERNATE:0x10000u);
}
static bool native_state(uint8_t id,esp_ota_img_states_t expected)
{
    const esp_partition_t *p=esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    return slot(p,id)&&slot(esp_ota_get_boot_partition(),id)&&
           !esp_ota_get_state_partition(p,&state)&&state==expected;
}
eg_ota_trial_t eg_ota_trial_status(const eg_ota_t *ota)
{return ota&&ota->caps?(eg_ota_trial_t)ota->trial:EG_OTA_TRIAL_UNKNOWN;}
bool eg_ota_sleep_quiescent(const eg_ota_t *ota)
{
    return ready(ota)&&ota->trial==EG_OTA_TRIAL_VALID&&ota->status.running_slot==ota->status.boot_slot&&
        !ota->held&&!ota->native_handle&&!ota->hash_active&&
        (ota->progress.state==EG_OTA_IDLE||ota->progress.state==EG_OTA_FAILED||ota->progress.state==EG_OTA_CANCELLED);
}
static esp_err_t hash_flash(const esp_partition_t *p,uint32_t bytes,void *scratch,size_t block,const uint8_t *expected)
{
    mbedtls_sha256_context hash;uint8_t digest[32];
    mbedtls_sha256_init(&hash);
    esp_err_t e=mbedtls_sha256_starts(&hash,0)?ESP_FAIL:ESP_OK;
    for(uint32_t off=0;!e&&off<bytes;){
        size_t n=bytes-off;if(n>block)n=block;
        e=esp_partition_read(p,off,scratch,n);
        if(!e&&mbedtls_sha256_update(&hash,scratch,n))e=ESP_FAIL;
        off+=(uint32_t)n;
    }
    if(!e&&mbedtls_sha256_finish(&hash,digest))e=ESP_FAIL;
    mbedtls_sha256_free(&hash);
    return e?e:memcmp(digest,expected,sizeof(digest))?ESP_ERR_INVALID_CRC:ESP_OK;
}
esp_err_t eg_ota_activate(eg_ota_t *ota,uint32_t token,void *scratch,size_t capacity)
{
    if(!scratch||capacity<EG_OTA_ACTIVATION_MIN_BYTES)return ESP_ERR_INVALID_ARG;
    if(!ready(ota)||!token||ota->progress.token!=token||ota->progress.state!=EG_OTA_STAGED||
       ota->trial!=EG_OTA_TRIAL_VALID||ota->native_handle||ota->hash_active||
       (ota->hold&&!ota->held))
        return ESP_ERR_INVALID_STATE;
    const esp_partition_t *p=eg_ota_activation_inactive(ota);
    if(!p||!native_state(ota->status.running_slot,ESP_OTA_IMG_VALID)){
        ota->trial=EG_OTA_TRIAL_UNKNOWN;
        return eg_ota_activation_quarantine(ota,ESP_ERR_INVALID_STATE);
    }
    if(!ota->progress.image_bytes||ota->progress.image_bytes>EG_OTA_SLOT_BYTES||
       ota->progress.written_bytes!=ota->progress.image_bytes)
        return eg_ota_activation_fail(ota,ESP_ERR_INVALID_STATE);
    size_t block=capacity>=EG_OTA_ACTIVATION_BUFFER_BYTES ?
        EG_OTA_ACTIVATION_BUFFER_BYTES : EG_OTA_ACTIVATION_MIN_BYTES;
    esp_err_t e=hash_flash(p,ota->progress.image_bytes,scratch,block,ota->expected_hash);
    if(e)return eg_ota_activation_fail(ota,e);
    /* Re-check actual slot and trial state immediately before writing metadata. */
    if(eg_ota_activation_inactive(ota)!=p||!native_state(ota->status.running_slot,ESP_OTA_IMG_VALID)){
        ota->trial=EG_OTA_TRIAL_UNKNOWN;
        return eg_ota_activation_quarantine(ota,ESP_ERR_INVALID_STATE);
    }
    e=esp_ota_set_boot_partition(p);
    if(e)return eg_ota_activation_quarantine(ota,e);
    esp_ota_img_states_t state;
    if(!slot(esp_ota_get_boot_partition(),ota->status.inactive_slot)||
       esp_ota_get_state_partition(p,&state)||state!=ESP_OTA_IMG_NEW)
        return eg_ota_activation_quarantine(ota,ESP_ERR_INVALID_STATE);
    ota->status.boot_slot=ota->status.inactive_slot;
    ota->progress.state=EG_OTA_ACTIVATED;return ESP_OK;
}
static bool in_trial(const eg_ota_t *ota)
{
    return ready(ota)&&ota->trial==EG_OTA_TRIAL_PENDING&&ota->progress.state==EG_OTA_IDLE&&
        !ota->native_handle&&!ota->hash_active&&(!ota->hold||ota->held)&&
        native_state(ota->status.running_slot,ESP_OTA_IMG_PENDING_VERIFY);
}
esp_err_t eg_ota_trial_accept(eg_ota_t *ota,bool healthy)
{
    if(!healthy)return ESP_ERR_INVALID_ARG;
    if(!in_trial(ota))return ESP_ERR_INVALID_STATE;
    esp_err_t e=esp_ota_mark_app_valid_cancel_rollback();
    if(e)return eg_ota_activation_quarantine(ota,e);
    if(!native_state(ota->status.running_slot,ESP_OTA_IMG_VALID))
        return eg_ota_activation_quarantine(ota,ESP_ERR_INVALID_STATE);
    ota->trial=EG_OTA_TRIAL_VALID;
    return eg_ota_activation_release(ota);
}
esp_err_t eg_ota_trial_reject(eg_ota_t *ota)
{
    if(!in_trial(ota))return ESP_ERR_INVALID_STATE;
    if(!esp_ota_check_rollback_is_possible())return ESP_ERR_NOT_SUPPORTED;
    esp_err_t e=esp_ota_mark_app_invalid_rollback();
    if(e)return eg_ota_activation_quarantine(ota,e);
    esp_ota_img_states_t state;
    if(!slot(esp_ota_get_boot_partition(),ota->status.inactive_slot)||
       esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)||state!=ESP_OTA_IMG_INVALID)
        return eg_ota_activation_quarantine(ota,ESP_ERR_INVALID_STATE);
    ota->trial=EG_OTA_TRIAL_REJECTED;
    ota->status.boot_slot=ota->status.inactive_slot;
    ota->progress.state=EG_OTA_ROLLBACK_SELECTED;return ESP_OK;
}
