#include "eg_ota_single.h"
#include "eg_firmware_single.h"
#include "esp_ota_ops.h"
#include <assert.h>
#include <string.h>
static esp_partition_t parts[]={
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,0x10000,0x80000,"recovery",false},
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,0x90000,0x300000,"ota_0",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,0x393000,0x2000,"otadata",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,0x390000,0x3000,"eg_config",false},
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,0,0,"extra",false}
};
static unsigned count=4,selected=0,accepted=0;
static bool descriptor_valid=true,ignore_selection,ignore_accept,legacy_descriptor;
#ifdef EG_REC_SD_APP
#include "nvs.h"
static bool pending_marker=true;
static unsigned disarms;
esp_err_t nvs_flash_init_partition(const char *p){assert(!strcmp(p,"eg_config"));return ESP_OK;}
esp_err_t nvs_flash_deinit_partition(const char *p){assert(!strcmp(p,"eg_config"));return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,nvs_open_mode_t m,nvs_handle_t *h)
{assert(!strcmp(p,"eg_config")&&!strcmp(ns,"eg_rec")&&m==NVS_READWRITE);*h=1;return ESP_OK;}
esp_err_t nvs_erase_key(nvs_handle_t h,const char *k)
{assert(h==1&&!strcmp(k,"sd_trial_v1"));if(!pending_marker)return ESP_ERR_NVS_NOT_FOUND;pending_marker=false;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1);disarms++;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1);}
#endif
static const esp_partition_t *running=&parts[1],*boot=&parts[1];
static esp_ota_img_states_t state=ESP_OTA_IMG_PENDING_VERIFY;
const esp_partition_t *esp_partition_find_first(esp_partition_type_t t,esp_partition_subtype_t s,const char *l)
{
 for(unsigned i=0;i<count;i++)if(parts[i].type==t&&parts[i].subtype==s&&(!l||!strcmp(l,parts[i].label)))return &parts[i];
 return NULL;
}
const esp_partition_t *esp_ota_get_running_partition(void){return running;}
const esp_partition_t *esp_ota_get_boot_partition(void){return boot;}
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p,esp_app_desc_t *d)
{
 assert(p==&parts[0]);memset(d,0,sizeof(*d));strcpy(d->project_name,descriptor_valid?"eg-recovery":"wrong");strcpy(d->version,legacy_descriptor?"0.0.1":"0.0.2");return ESP_OK;
}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p){assert(p==&parts[0]);selected++;if(!ignore_selection)boot=p;return ESP_OK;}
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p,esp_ota_img_states_t *s){assert(p==&parts[1]);*s=state;return ESP_OK;}
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void){accepted++;if(!ignore_accept)state=ESP_OTA_IMG_VALID;return ESP_OK;}
static void unified(void)
{
 running=boot=&parts[1];state=ESP_OTA_IMG_PENDING_VERIFY;selected=accepted=0;
 const eg_manager_t manager={.name="core",.id=0,.flags=EG_MANAGER_REQUIRED};
 eg_lifecycle_t lc={.managers=&manager,.count=1,.valid=true,.attempted=true,.mode=EG_BOOT_NORMAL};
 lc.states[0]=EG_MANAGER_ACTIVE;
 eg_firmware_t fw={0};eg_firmware_status_t s;
 eg_firmware_health_t h={.required=1,.passed=0};
 assert(!eg_firmware_single_bind(&fw)&&eg_firmware_single_bind(&fw)==ESP_ERR_INVALID_STATE);
 assert(!eg_firmware_status(&fw,&s)&&s.strategy==EG_FW_SINGLE&&s.phase==EG_FW_TRIAL);
 assert(eg_firmware_activate(&fw,&lc,0,NULL,0)==ESP_ERR_INVALID_STATE&&!selected);
 assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&!accepted);
 h.passed=1;lc.mode=EG_BOOT_DEGRADED;
 assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&!accepted);
 lc.mode=EG_BOOT_NORMAL;lc.states[0]=EG_MANAGER_STOPPED;
 assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&!accepted);
 lc.states[0]=EG_MANAGER_ACTIVE;
 assert(!eg_firmware_accept(&fw,&lc,&h)&&accepted==1);
 assert(!eg_firmware_status(&fw,&s)&&s.phase==EG_FW_READY);
 assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE&&accepted==1);
 assert(eg_firmware_activate(&fw,&lc,1,NULL,0)==ESP_ERR_INVALID_ARG&&!selected);
 assert(!eg_firmware_activate(&fw,&lc,0,NULL,0)&&selected==1&&eg_firmware_restart_ready(&fw));
 assert(!eg_firmware_status(&fw,&s)&&s.phase==EG_FW_RESTART_SELECTED&&s.boot==EG_FW_SLOT_RECOVERY);
 /* A different owner cannot inherit the prior restart authorization. */
 eg_firmware_t other={0};assert(!eg_firmware_single_bind(&other)&&!eg_firmware_restart_ready(&other));
 boot=&parts[1];assert(!eg_firmware_restart_ready(&fw));
 fw=(eg_firmware_t){0};assert(!eg_firmware_single_bind(&fw));state=ESP_OTA_IMG_PENDING_VERIFY;
#ifdef EG_REC_SD_APP
 pending_marker=true;unsigned before=disarms;
#endif
 lc.mode=EG_BOOT_SAFE;assert(!eg_firmware_reject(&fw,&lc)&&selected==2&&eg_firmware_restart_ready(&fw));
#ifdef EG_REC_SD_APP
 assert(pending_marker&&disarms==before);
#endif
 boot=&parts[1];fw=(eg_firmware_t){0};assert(!eg_firmware_single_bind(&fw));lc.mode=EG_BOOT_NORMAL;
 ignore_accept=true;assert(eg_firmware_accept(&fw,&lc,&h)==ESP_ERR_INVALID_STATE);
 assert(eg_firmware_status(&fw,&s)==ESP_ERR_INVALID_STATE&&s.phase==EG_FW_QUARANTINED&&!eg_firmware_restart_ready(&fw));
#ifdef EG_REC_SD_APP
 assert(pending_marker&&disarms==before);
#endif
 ignore_accept=false;state=ESP_OTA_IMG_VALID;fw=(eg_firmware_t){0};assert(!eg_firmware_single_bind(&fw));
 ignore_selection=true;assert(eg_firmware_activate(&fw,&lc,0,NULL,0)==ESP_ERR_INVALID_STATE);
 assert(eg_firmware_status(&fw,&s)==ESP_ERR_INVALID_STATE&&s.phase==EG_FW_QUARANTINED);
 ignore_selection=false;
}
int main(void)
{
#ifdef EG_REC_SD_APP
 assert(eg_ota_single_sd_auto_available());descriptor_valid=false;assert(!eg_ota_single_sd_auto_available());descriptor_valid=true;
 legacy_descriptor=true;assert(!eg_ota_single_sd_auto_available());legacy_descriptor=false;
#else
 assert(!eg_ota_single_sd_auto_available());
#endif
 assert(eg_ota_single_accept(false)==ESP_ERR_INVALID_STATE&&!accepted);
 assert(eg_ota_single_accept(true)==ESP_OK&&accepted==1);
#ifdef EG_REC_SD_APP
 assert(!pending_marker&&disarms==1);
#endif
 assert(eg_ota_single_accept(true)==ESP_OK&&accepted==1);
 count=5;assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&!selected);count=4;
 descriptor_valid=false;assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_VERSION&&!selected);descriptor_valid=true;
 parts[0].size--;assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&!selected);parts[0].size++;
 assert(eg_ota_single_select_recovery()==ESP_OK&&selected==1);
 assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&selected==1);
 assert(eg_ota_single_accept(true)==ESP_ERR_INVALID_STATE&&accepted==1);
 running=&parts[0];assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&selected==1);
 unified();
 return 0;
}
