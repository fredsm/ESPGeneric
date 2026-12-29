#include "eg_ota.h"
#include "eg_board.h"
#include "eg_features_generated.h"
#include "esp_app_desc.h"
#include "esp_flash.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include <string.h>

_Static_assert(sizeof(eg_ota_t)<=32,"OTA foundation resident budget");
_Static_assert(sizeof(EG_OTA_COMPATIBILITY_ID)==EG_OTA_COMPATIBILITY_BYTES,"invalid compatibility digest");

static const esp_partition_t *part(esp_partition_type_t type,esp_partition_subtype_t subtype,
                                  const char *label,uint32_t offset,uint32_t size)
{
    const esp_partition_t *p=esp_partition_find_first(type,subtype,label);
    return p&&p->address==offset&&p->size==size?p:NULL;
}
static int slot(const esp_partition_t *p,const esp_partition_t *a,const esp_partition_t *b)
{
    if(!p||p->type!=ESP_PARTITION_TYPE_APP)return -1;
    if(p->address==a->address&&p->size==a->size&&p->subtype==a->subtype)return 0;
    if(p->address==b->address&&p->size==b->size&&p->subtype==b->subtype)return 1;
    return -1;
}
eg_ota_identity_t eg_ota_identity(void)
{
    const eg_board_info_t *board=eg_board_info();
    return (eg_ota_identity_t){board->target,board->id,board->variant,
        esp_app_get_description()->version,EG_OTA_COMPATIBILITY_ID,EG_OTA_LAYOUT_VERSION};
}
esp_err_t eg_ota_init(eg_ota_t *ota,eg_capabilities_t *caps)
{
    if(!ota||!caps)return ESP_ERR_INVALID_ARG;
    if(ota->caps||!(caps->compiled&EG_CAP_OTA)||(caps->ready&EG_CAP_OTA))return ESP_ERR_INVALID_STATE;
    uint32_t flash=0;
    esp_err_t err=esp_flash_get_size(NULL,&flash);
    if(err)return err;
    if(flash<(uint32_t)eg_board_info()->configured_flash_mb*UINT32_C(1048576)||flash<UINT32_C(0x320000))
        return ESP_ERR_INVALID_SIZE;
    const esp_partition_t *a=part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"ota_0",0x10000,EG_OTA_SLOT_BYTES);
    const esp_partition_t *b=part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,"ota_1",0x220000,EG_OTA_SLOT_BYTES);
    if(!a||!b||!part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,"otadata",0x213000,0x2000)||
        !part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs",0x9000,0x6000)||
        !part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_PHY,"phy_init",0xf000,0x1000)||
        !part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"eg_config",0x110000,0x3000)||
        esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,NULL))
        return ESP_ERR_INVALID_STATE;
#ifdef EG_BUILD_HAS_STORAGE_FLASH
    if(!part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"eg_data",0x113000,0x100000))return ESP_ERR_INVALID_STATE;
#else
    if(esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"eg_data"))return ESP_ERR_INVALID_STATE;
#endif
    int running=slot(esp_ota_get_running_partition(),a,b),boot=slot(esp_ota_get_boot_partition(),a,b);
    if(running<0||boot<0)return ESP_ERR_INVALID_STATE;
    if(!eg_capabilities_set_ready(caps,EG_CAP_OTA,true))return ESP_ERR_INVALID_STATE;
    *ota=(eg_ota_t){.caps=caps,.status={flash,EG_OTA_SLOT_BYTES,(uint8_t)running,(uint8_t)boot,(uint8_t)(1-running)}};
    return ESP_OK;
}
esp_err_t eg_ota_shutdown(eg_ota_t *ota)
{
    if(!ota||!ota->caps)return ESP_ERR_INVALID_STATE;
    (void)eg_capabilities_set_ready(ota->caps,EG_CAP_OTA,false);
    *ota=(eg_ota_t){0};return ESP_OK;
}
bool eg_ota_status(const eg_ota_t *ota,eg_ota_status_t *out)
{
    if(!out)return false;
    *out=(eg_ota_status_t){0};
    if(!ota||!ota->caps||!(ota->caps->ready&EG_CAP_OTA))return false;
    *out=ota->status;return true;
}
esp_err_t eg_ota_compatible(const eg_ota_t *ota,const eg_ota_candidate_t *candidate)
{
    if(!candidate)return ESP_ERR_INVALID_ARG;
    eg_ota_status_t status;
    if(!eg_ota_status(ota,&status)||status.running_slot!=status.boot_slot)return ESP_ERR_INVALID_STATE;
    if(candidate->layout_version!=EG_OTA_LAYOUT_VERSION||
       memcmp(candidate->compatibility,EG_OTA_COMPATIBILITY_ID,EG_OTA_COMPATIBILITY_BYTES))
        return ESP_ERR_INVALID_VERSION;
    return candidate->image_bytes&&candidate->image_bytes<=status.slot_bytes?ESP_OK:ESP_ERR_INVALID_SIZE;
}
