#include "eg_management_tools.h"
#include "eg_reference_tools.h"
#include "eg_system.h"
static const uint16_t allowed[]={EG_REF_UPTIME,EG_REF_FREE_HEAP};
static void put(uint8_t *p,uint32_t v,unsigned n)
{for(unsigned i=0;i<n;++i)p[i]=(uint8_t)(v>>(8*i));}
static bool admitted(const eg_tool_descriptor_t *d)
{
    if(!d||d->context||d->required||d->may_be_inactive||d->flags)return false;
    /* Identity and provider pointer must agree. A reused ID or locally
     * installed hardware/control tool is never remotely executable. */
    return (d->id==EG_REF_UPTIME&&d->ops==&eg_ref_uptime_ops)||
           (d->id==EG_REF_FREE_HEAP&&d->ops==&eg_ref_heap_ops);
}
esp_err_t eg_management_tool_catalog(void *ctx,const uint8_t *request,size_t n,eg_management_value_t *out)
{
    (void)request;
    if(!ctx||!out||n)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};eg_tools_t *m=ctx;
    if(!m->initialized||!m->binding)return ESP_ERR_INVALID_STATE;
    uint8_t count=0;
    for(size_t i=0;i<sizeof(allowed)/sizeof(allowed[0]);++i){
        const eg_tool_descriptor_t *d=eg_tools_find(m,allowed[i]);
        if(!admitted(d))continue;
        uint8_t *p=out->bytes+1+3*count++;
        put(p,d->id,2);p[2]=(uint8_t)eg_tools_availability(m,d->id);
    }
    out->bytes[0]=count;out->length=(uint8_t)(1+3*count);return ESP_OK;
}
esp_err_t eg_management_tool_run(void *ctx,const uint8_t *request,size_t n,eg_management_value_t *out)
{
    if(!ctx||!out||!request||n!=2)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};eg_tools_t *m=ctx;
    if(!m->initialized||!m->binding)return ESP_ERR_INVALID_STATE;
    uint16_t id=(uint16_t)(request[0]|((uint16_t)request[1]<<8));
    const eg_tool_descriptor_t *d=eg_tools_find(m,id);
    if(!admitted(d))return ESP_ERR_NOT_SUPPORTED;
    if(eg_tools_availability(m,id)!=EG_TOOL_READY)return ESP_ERR_INVALID_STATE;
    uint32_t token=0;
    esp_err_t e=eg_tools_invoke(m,&(eg_tool_request_t){.id=id},eg_system_uptime_us(),&token);
    if(!token)return e?e:ESP_ERR_INVALID_STATE;
    eg_tool_status_t status;
    if(!eg_tools_query(m,token,&status))return ESP_ERR_INVALID_STATE;
    /* Reviewed operations complete in start. A contract violation may
     * never turn a remote call into unattended/background execution. */
    if(status.state==EG_TOOL_RUNNING){
        e=eg_tools_cancel_run(m,token);
        return e?e:ESP_ERR_INVALID_STATE;
    }
    if(status.id!=id||(status.state!=EG_TOOL_COMPLETED&&status.state!=EG_TOOL_FAILED&&
        status.state!=EG_TOOL_CLEANUP_FAILED))return ESP_ERR_INVALID_STATE;
    uint8_t *p=out->bytes;
    put(p,token,4);put(p+4,id,2);p[6]=status.state;p[7]=status.result.type;
    put(p+8,status.result.value,4);put(p+12,(uint32_t)status.error,4);
    put(p+16,(uint32_t)status.cleanup_error,4);
    out->length=EG_MGMT_TOOL_RUN_BYTES;return ESP_OK; /* accepted even on tool failure; report terminal status */
}
