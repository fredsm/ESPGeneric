#include "eg_firmware_single.h"
#include "eg_firmware_backend.h"
#include "eg_ota_single.h"
#include "single_layout.h"

enum { SELECTED=1, UNCERTAIN=2 };
static esp_err_t status(const eg_firmware_t *fw,eg_firmware_status_t *out)
{
    if(fw->flags&UNCERTAIN){out->phase=EG_FW_QUARANTINED;return ESP_ERR_INVALID_STATE;}
    const esp_partition_t *factory,*app;
    if(!eg_single_layout(&factory,&app)||!eg_single_is(esp_ota_get_running_partition(),app))return ESP_ERR_INVALID_STATE;
    out->running=EG_FW_SLOT_A;
    const esp_partition_t *boot=esp_ota_get_boot_partition();
    if(eg_single_is(boot,factory)){
        out->boot=EG_FW_SLOT_RECOVERY;
        if(!(fw->flags&SELECTED))return ESP_ERR_INVALID_STATE; /* external selection not armed */
        out->phase=EG_FW_RESTART_SELECTED;out->restart_ready=true;return ESP_OK;
    }
    if(!eg_single_is(boot,app)||(fw->flags&SELECTED))return ESP_ERR_INVALID_STATE;
    out->boot=EG_FW_SLOT_A;
    esp_ota_img_states_t native;
    esp_err_t e=esp_ota_get_state_partition(app,&native);if(e)return e;
    if(native==ESP_OTA_IMG_VALID)out->phase=EG_FW_READY;
    else if(native==ESP_OTA_IMG_PENDING_VERIFY)out->phase=EG_FW_TRIAL;
    else return ESP_ERR_INVALID_STATE;
    return ESP_OK;
}
static esp_err_t select_factory(eg_firmware_t *fw,eg_firmware_phase_t phase)
{
    eg_firmware_status_t s={0};
    if(status(fw,&s)||s.phase!=phase)return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_ota_single_select_recovery();
    if(e){fw->flags=UNCERTAIN;return e;}
    fw->flags=SELECTED;
    if(status(fw,&s)||!s.restart_ready){fw->flags=UNCERTAIN;return ESP_ERR_INVALID_STATE;}
    return ESP_OK;
}
static esp_err_t activate(eg_firmware_t *fw,uint32_t token,void *scratch,size_t capacity)
{
    if(token||scratch||capacity)return ESP_ERR_INVALID_ARG;
    return select_factory(fw,EG_FW_READY);
}
static esp_err_t accept(eg_firmware_t *fw)
{
    eg_firmware_status_t s={0};
    if(status(fw,&s)||s.phase!=EG_FW_TRIAL)return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_ota_single_accept(true);
    if(e){fw->flags=UNCERTAIN;return e;}
    if(status(fw,&s)||s.phase!=EG_FW_READY){fw->flags=UNCERTAIN;return ESP_ERR_INVALID_STATE;}
    return ESP_OK;
}
static esp_err_t reject(eg_firmware_t *fw){return select_factory(fw,EG_FW_TRIAL);}
static const eg_firmware_backend_t backend={EG_FW_SINGLE,status,activate,accept,reject};
esp_err_t eg_firmware_single_bind(eg_firmware_t *fw)
{return eg_firmware_bind(fw,&backend,NULL);}
