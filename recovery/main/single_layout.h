#pragma once
#include "esp_partition.h"
#include "esp_ota_ops.h"
#define EG_SINGLE_RECOVERY_OFFSET 0x10000u
#ifdef EG_REC_NET_LAYOUT
#define EG_SINGLE_RECOVERY_SIZE 0x200000u
#define EG_SINGLE_APP_OFFSET 0x210000u
#define EG_SINGLE_CONFIG_OFFSET 0x510000u
#define EG_SINGLE_DATA_OFFSET 0x513000u
#else
#define EG_SINGLE_RECOVERY_SIZE 0x80000u
#define EG_SINGLE_APP_OFFSET 0x90000u
#define EG_SINGLE_CONFIG_OFFSET 0x390000u
#define EG_SINGLE_DATA_OFFSET 0x393000u
#endif
#define EG_SINGLE_APP_SIZE 0x300000u
static inline const esp_partition_t *eg_single_part(esp_partition_type_t type,
    esp_partition_subtype_t subtype,const char *label,uint32_t offset,uint32_t size)
{
    const esp_partition_t *p=esp_partition_find_first(type,subtype,label);
    return p&&p->address==offset&&p->size==size?p:NULL;
}
static inline bool eg_single_layout(const esp_partition_t **recovery,const esp_partition_t **app)
{
    *recovery=eg_single_part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,
        "recovery",EG_SINGLE_RECOVERY_OFFSET,EG_SINGLE_RECOVERY_SIZE);
    *app=eg_single_part(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,
        "ota_0",EG_SINGLE_APP_OFFSET,EG_SINGLE_APP_SIZE);
    return *recovery&&*app&&
        eg_single_part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,"otadata",EG_SINGLE_DATA_OFFSET,0x2000)&&
        eg_single_part(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"eg_config",EG_SINGLE_CONFIG_OFFSET,0x3000)&&
        !esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,NULL);
}
static inline bool eg_single_is(const esp_partition_t *p,const esp_partition_t *wanted)
{
    return p&&wanted&&p->type==wanted->type&&p->subtype==wanted->subtype&&
        p->address==wanted->address&&p->size==wanted->size;
}
