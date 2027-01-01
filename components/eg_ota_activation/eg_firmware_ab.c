#include "eg_firmware_ab.h"
#include "eg_ota_activation.h"
#include "eg_firmware_backend.h"
#include "esp_ota_ops.h"

static bool slot(const esp_partition_t *p,uint8_t id)
{
    return p&&id<=1&&p->type==ESP_PARTITION_TYPE_APP&&p->size==EG_OTA_SLOT_BYTES&&
        p->subtype==(id?ESP_PARTITION_SUBTYPE_APP_OTA_1:ESP_PARTITION_SUBTYPE_APP_OTA_0)&&
        p->address==(id?EG_LAYOUT_ALTERNATE:0x10000u);
}
static esp_err_t status(const eg_firmware_t *fw,eg_firmware_status_t *out)
{
    const eg_ota_t *ota=fw->context;
    eg_ota_status_t s;eg_ota_progress_t p;
    if(!eg_ota_progress(ota,&p))return ESP_ERR_INVALID_STATE;
    if(p.state==EG_OTA_QUARANTINED||p.cleanup_error){out->phase=EG_FW_QUARANTINED;return ESP_ERR_INVALID_STATE;}
    if(!eg_ota_status(ota,&s))return ESP_ERR_INVALID_STATE;
    const esp_partition_t *running=esp_ota_get_running_partition(),*boot=esp_ota_get_boot_partition();
    if(!slot(running,s.running_slot)||!slot(boot,s.boot_slot))return ESP_ERR_INVALID_STATE;
    out->running=s.running_slot;out->boot=s.boot_slot;
    esp_ota_img_states_t native;
    if(s.running_slot!=s.boot_slot){
        if(p.state==EG_OTA_ACTIVATED&&eg_ota_trial_status(ota)==EG_OTA_TRIAL_VALID){
            if(esp_ota_get_state_partition(boot,&native)||native!=ESP_OTA_IMG_NEW)return ESP_ERR_INVALID_STATE;
        }else if(p.state==EG_OTA_ROLLBACK_SELECTED&&eg_ota_trial_status(ota)==EG_OTA_TRIAL_REJECTED){
            if(esp_ota_get_state_partition(running,&native)||native!=ESP_OTA_IMG_INVALID)return ESP_ERR_INVALID_STATE;
        }else return ESP_ERR_INVALID_STATE;
        out->phase=EG_FW_RESTART_SELECTED;out->restart_ready=true;return ESP_OK;
    }
    if(esp_ota_get_state_partition(running,&native))return ESP_ERR_INVALID_STATE;
    if(native==ESP_OTA_IMG_PENDING_VERIFY&&eg_ota_trial_status(ota)==EG_OTA_TRIAL_PENDING&&p.state==EG_OTA_IDLE){
        out->phase=EG_FW_TRIAL;return ESP_OK;
    }
    if(native!=ESP_OTA_IMG_VALID||eg_ota_trial_status(ota)!=EG_OTA_TRIAL_VALID)return ESP_ERR_INVALID_STATE;
    switch(p.state){
    case EG_OTA_WRITING:out->phase=EG_FW_WRITING;break;
    case EG_OTA_STAGED:out->phase=EG_FW_STAGED;break;
    case EG_OTA_IDLE:case EG_OTA_CANCELLED:case EG_OTA_FAILED:out->phase=EG_FW_READY;break;
    default:return ESP_ERR_INVALID_STATE;
    }
    return ESP_OK;
}
static esp_err_t activate(eg_firmware_t *fw,uint32_t token,void *scratch,size_t capacity)
{return eg_ota_activate(fw->context,token,scratch,capacity);}
static esp_err_t accept(eg_firmware_t *fw){return eg_ota_trial_accept(fw->context,true);}
static esp_err_t reject(eg_firmware_t *fw){return eg_ota_trial_reject(fw->context);}
static const eg_firmware_backend_t backend={EG_FW_AB,status,activate,accept,reject};
esp_err_t eg_firmware_ab_bind(eg_firmware_t *fw,eg_ota_t *ota)
{return ota?eg_firmware_bind(fw,&backend,ota):ESP_ERR_INVALID_ARG;}
