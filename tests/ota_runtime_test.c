#include "eg_ota.h"
#include "eg_board.h"
#include "eg_features_generated.h"
#include "esp_partition.h"
#include "esp_flash.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include <assert.h>
#include <string.h>
static eg_board_info_t board={.id="generic",.variant="f4r0",.target=TARGET_NAME,.configured_flash_mb=4};
static esp_app_desc_t desc={.version="0.0.1"};
static esp_partition_t parts[]={
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,0x10000,0x100000,"ota_0",false},
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,0x220000,0x100000,"ota_1",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,0x213000,0x2000,"otadata",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,0x9000,0x6000,"nvs",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_PHY,0xf000,0x1000,"phy_init",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,0x110000,0x3000,"eg_config",false},
 {ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,0x113000,0x100000,"eg_data",false},
 {ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,0x10000,0x100000,"factory",false}
};
static unsigned mask=0x3f;
static int running=0,boot=0;
static uint32_t flash_bytes=4*1048576;
static esp_err_t flash_error;
const eg_board_info_t *eg_board_info(void){return &board;}
const esp_app_desc_t *esp_app_get_description(void){return &desc;}
esp_err_t esp_flash_get_size(esp_flash_t *f,uint32_t *s){assert(!f);*s=flash_bytes;return flash_error;}
const esp_partition_t *esp_partition_find_first(esp_partition_type_t t,esp_partition_subtype_t s,const char *name)
{
 for(unsigned i=0;i<sizeof(parts)/sizeof(*parts);++i)
  if((mask&(1u<<i))&&parts[i].type==t&&parts[i].subtype==s&&(!name||!strcmp(parts[i].label,name)))return &parts[i];
 return NULL;
}
const esp_partition_t *esp_ota_get_running_partition(void){return running<0?NULL:&parts[running];}
const esp_partition_t *esp_ota_get_boot_partition(void){return boot<0?NULL:&parts[boot];}
int main(void)
{
#ifdef EG_BUILD_HAS_STORAGE_FLASH
 mask|=1u<<6;
#endif
 eg_capabilities_t caps;eg_ota_t ota={0};eg_ota_status_t status;
 eg_ota_identity_t identity=eg_ota_identity();
 assert(!strcmp(identity.target,TARGET_NAME)&&!strcmp(identity.version,"0.0.1"));
 assert(!strcmp(identity.compatibility,EG_OTA_COMPATIBILITY_ID)&&identity.layout_version==1);
 assert(eg_capabilities_init(&caps,0,0,0));
 assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);
 assert(eg_capabilities_init(&caps,0,0,EG_CAP_OTA));
 assert(!eg_ota_status(&ota,&status)&&!status.slot_bytes);
 assert(!eg_ota_status(&ota,NULL));
 flash_error=ESP_FAIL;assert(eg_ota_init(&ota,&caps)==ESP_FAIL&&!caps.ready);flash_error=0;
 flash_bytes=2*1048576;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_SIZE);flash_bytes=4*1048576;
 unsigned valid=mask;
 for(unsigned i=0;i<6;++i){mask=valid&~(1u<<i);assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE&&!caps.ready);}
 mask=valid^(1u<<6);assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);
 mask=valid|(1u<<7);assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);mask=valid;
 parts[1].size--;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);parts[1].size++;
 parts[2].address++;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);parts[2].address--;
 running=-1;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);running=0;
 boot=7;assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);boot=0;
 assert(eg_ota_init(&ota,&caps)==ESP_OK&&(caps.ready&EG_CAP_OTA));
 assert(eg_ota_init(&ota,&caps)==ESP_ERR_INVALID_STATE);
 assert(eg_ota_status(&ota,&status)&&status.running_slot==0&&status.boot_slot==0&&status.inactive_slot==1&&status.slot_bytes==EG_OTA_SLOT_BYTES);
 eg_ota_candidate_t c={.compatibility=EG_OTA_COMPATIBILITY_ID,.layout_version=1,.image_bytes=EG_OTA_SLOT_BYTES};
 assert(eg_ota_compatible(&ota,&c)==ESP_OK);
 c.image_bytes++;assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_SIZE);
 c.image_bytes=0;assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_SIZE);
 c.image_bytes=1;c.compatibility[64]='x';assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_VERSION);c.compatibility[64]=0;
 c.layout_version=2;assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_VERSION);c.layout_version=1;
 assert(eg_ota_compatible(&ota,NULL)==ESP_ERR_INVALID_ARG);
 assert(eg_ota_shutdown(&ota)==ESP_OK&&!caps.ready&&!ota.caps);
 assert(eg_ota_shutdown(&ota)==ESP_ERR_INVALID_STATE);
 running=1;boot=0;assert(eg_ota_init(&ota,&caps)==ESP_OK);
 assert(eg_ota_status(&ota,&status)&&status.inactive_slot==0&&status.boot_slot==0);
 assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_STATE);
 assert(eg_ota_shutdown(&ota)==ESP_OK);boot=1;
 assert(eg_ota_init(&ota,&caps)==ESP_OK&&eg_ota_compatible(&ota,&c)==ESP_OK);
 assert(eg_capabilities_set_ready(&caps,EG_CAP_OTA,false));
 assert(eg_ota_compatible(&ota,&c)==ESP_ERR_INVALID_STATE);
 assert(eg_ota_shutdown(&ota)==ESP_OK);
 return 0;
}
