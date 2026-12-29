#include "eg_management_config.h"

static eg_config_t decode(const uint8_t *p)
{
    return (eg_config_t){p[0],p[1],p[2]};
}

static bool equal(eg_config_t a,eg_config_t b)
{
    return a.safe_boot==b.safe_boot && a.boot_report==b.boot_report &&
           a.power_saving==b.power_saving;
}

esp_err_t eg_management_config_read(void *ctx,const uint8_t *request,size_t length,
                                    eg_management_value_t *out)
{
    (void)request;
    if(!ctx||!out||length)return ESP_ERR_INVALID_ARG;
    const eg_config_state_t *s=ctx;
    out->bytes[0]=EG_CONFIG_SCHEMA;
    out->bytes[1]=(uint8_t)s->status;
    out->bytes[2]=(uint8_t)eg_config_writable(s);
    out->bytes[3]=s->value.safe_boot;
    out->bytes[4]=s->value.boot_report;
    out->bytes[5]=s->value.power_saving;
    for(unsigned i=0;i<4;++i)out->bytes[6+i]=(uint8_t)((uint32_t)s->error>>(8*i));
    out->length=EG_MGMT_CONFIG_BYTES;
    return ESP_OK;
}

esp_err_t eg_management_config_save(void *ctx,const uint8_t *request,size_t length,
                                    eg_management_value_t *out)
{
    if(!ctx||!out||!request||length!=EG_MGMT_CONFIG_SAVE_BYTES)return ESP_ERR_INVALID_ARG;
    eg_config_state_t *s=ctx;
    const eg_config_t expected=decode(request), next=decode(request+3);
    if(!eg_config_valid(expected)||!eg_config_valid(next))return ESP_ERR_INVALID_ARG;
    if(!eg_config_writable(s)||!equal(expected,s->value))return ESP_ERR_INVALID_STATE;
    const eg_config_save_result_t result=eg_config_save(s,next);
    switch(result){
    case EG_SAVE_OK: case EG_SAVE_UNCHANGED:
        out->bytes[0]=(uint8_t)result;out->length=1;return ESP_OK;
    case EG_SAVE_INVALID:return ESP_ERR_INVALID_ARG;
    case EG_SAVE_BLOCKED:return ESP_ERR_INVALID_STATE;
    default:return s->error?s->error:ESP_FAIL;
    }
}
