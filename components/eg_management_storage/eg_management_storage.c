#include "eg_management_storage.h"
_Static_assert(EG_MGMT_STORAGE_STATUS_MAX<=EG_MANAGEMENT_BYTES,"storage snapshot budget");
static void put(uint8_t *p,uint32_t v)
{for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
esp_err_t eg_management_storage_status(void *ctx,const uint8_t *request,size_t n,eg_management_value_t *out)
{
    (void)request;
    if(!ctx||!out||n)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    for(size_t i=0;i<EG_STORAGE_VOLUME_LIMIT;++i){
        eg_storage_volume_info_t info;
        esp_err_t e=eg_storage_volume_info(ctx,i,&info);
        if(e==ESP_ERR_NOT_FOUND)break;
        if(e){*out=(eg_management_value_t){0};return e;}
        uint8_t *p=out->bytes+1+i*EG_MGMT_STORAGE_RECORD;
        p[0]=info.id;p[1]=info.kind;p[2]=info.capabilities;p[3]=info.status.state;
        p[4]=info.status.writable;p[5]=info.handles;
        put(p+6,(uint32_t)info.status.error);put(p+10,(uint32_t)info.status.cleanup_error);
        ++out->bytes[0];
    }
    out->length=(uint8_t)(1+out->bytes[0]*EG_MGMT_STORAGE_RECORD);return ESP_OK;
}
