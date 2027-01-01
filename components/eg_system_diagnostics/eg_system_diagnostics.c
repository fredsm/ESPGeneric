#include "eg_system_diagnostics.h"
static void put32(uint8_t *b,uint32_t v)
{for(unsigned i=0;i<4;++i)b[i]=(uint8_t)(v>>(8*i));}
#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
_Static_assert(EG_PRESSURE_WORDS*4 <= EG_MANAGEMENT_BYTES,"resource diagnostic frame");
esp_err_t eg_system_resource_diagnostic(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    (void)ctx;
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    uint32_t words[EG_PRESSURE_WORDS];
    if(!req||n!=1||!eg_work_page(req[0],words))return ESP_ERR_INVALID_ARG;
    for(unsigned i=0;i<EG_PRESSURE_WORDS;++i)put32(out->bytes+4*i,words[i]);
    out->length=sizeof(words);
    return ESP_OK;
}
#endif
esp_err_t eg_system_diagnostics(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    (void)req;
    if(!ctx||!out||n)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    const eg_system_diagnostic_sources_t *s=ctx;
    if(!s->lifecycle||!s->lifecycle->valid||!s->resources||!s->events||!s->config)return ESP_ERR_INVALID_STATE;
    const eg_lifecycle_t *l=s->lifecycle;
    uint32_t active=0,failed=0,blocked=0,retained=0;
    for(unsigned i=0;i<EG_MANAGER_LIMIT;++i){
        uint32_t bit=EG_MANAGER_BIT(i);
        switch(l->states[i]){
            case EG_MANAGER_ACTIVE:active|=bit;break;
            case EG_MANAGER_FAILED:failed|=bit;break;
            case EG_MANAGER_BLOCKED:blocked|=bit;break;
            case EG_MANAGER_CLEANUP_FAILED:failed|=bit;retained|=bit;break;
            case EG_MANAGER_RETAINED:retained|=bit;break;
            default:break;
        }
    }
    uint8_t *v=out->bytes;v[0]=l->mode;v[1]=l->count;v[2]=s->resources->count;v[3]=(uint8_t)s->config->status;
    put32(v+4,s->events->dropped);put32(v+8,(uint32_t)s->config->error);
    put32(v+12,active);put32(v+16,failed);put32(v+20,blocked);put32(v+24,retained);
    v[28]=s->events->count;v[29]=eg_config_writable(s->config);
    out->length=30;return ESP_OK;
}
esp_err_t eg_system_manager_diagnostic(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    if(!ctx||!out||!req||n!=1||req[0]>=EG_MANAGER_LIMIT)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    const eg_system_diagnostic_sources_t *s=ctx;
    if(!s->lifecycle||!s->lifecycle->valid)return ESP_ERR_INVALID_STATE;
    unsigned id=req[0];out->bytes[0]=(uint8_t)id;out->bytes[1]=s->lifecycle->states[id];
    put32(out->bytes+2,(uint32_t)s->lifecycle->errors[id]);out->length=6;return ESP_OK;
}
