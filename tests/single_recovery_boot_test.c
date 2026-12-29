#include "eg_ota_single.h"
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
static bool descriptor_valid=true;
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
 assert(p==&parts[0]);memset(d,0,sizeof(*d));strcpy(d->project_name,descriptor_valid?"eg-recovery":"wrong");return ESP_OK;
}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p){assert(p==&parts[0]);selected++;boot=p;return ESP_OK;}
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p,esp_ota_img_states_t *s){assert(p==&parts[1]);*s=state;return ESP_OK;}
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void){accepted++;state=ESP_OTA_IMG_VALID;return ESP_OK;}
int main(void)
{
 assert(eg_ota_single_accept(false)==ESP_ERR_INVALID_STATE&&!accepted);
 assert(eg_ota_single_accept(true)==ESP_OK&&accepted==1);
 assert(eg_ota_single_accept(true)==ESP_OK&&accepted==1);
 count=5;assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&!selected);count=4;
 descriptor_valid=false;assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_VERSION&&!selected);descriptor_valid=true;
 parts[0].size--;assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&!selected);parts[0].size++;
 assert(eg_ota_single_select_recovery()==ESP_OK&&selected==1);
 assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&selected==1);
 assert(eg_ota_single_accept(true)==ESP_ERR_INVALID_STATE&&accepted==1);
 running=&parts[0];assert(eg_ota_single_select_recovery()==ESP_ERR_INVALID_STATE&&selected==1);
 return 0;
}
