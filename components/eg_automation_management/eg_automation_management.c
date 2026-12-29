#include "eg_automation_management.h"
#include "eg_system.h"
#include <string.h>
_Static_assert(EG_AUTO_META_BYTES==EG_MANAGEMENT_BYTES&&EG_TOOL_ARG_LIMIT==2&&EG_AUTOMATION_NAME_MAX==23,"metadata wire layout");
static void put(uint8_t *p,uint64_t v,unsigned n)
{for(unsigned i=0;i<n;++i)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t get(const uint8_t *p,unsigned n)
{uint32_t v=0;for(unsigned i=0;i<n;++i)v|=(uint32_t)p[i]<<(8*i);return v;}
static bool writable(const eg_automation_t *m)
{return m&&m->initialized&&m->started&&!m->quarantined;}
static void meta(const eg_automation_rule_t *r,uint8_t *p)
{
    put(p,r->id,2);put(p+2,r->tool_id,2);put(p+4,r->timeout_s,2);put(p+6,r->utc_minute,2);
    p[8]=r->trigger;p[9]=r->enabled;p[10]=r->argument_count;p[11]=r->weekdays;
    p[12]=r->event_type;p[13]=r->event_source;p[14]=r->event_detail;p[15]=r->event_op;
    put(p+16,r->initial_delay_s,4);put(p+20,r->interval_s,4);put(p+24,r->required_ready,4);
    put(p+28,(uint32_t)r->event_value,4);
    for(unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i)put(p+32+4*i,r->arguments[i].value,4);
    memcpy(p+40,r->name,strlen(r->name)+1);
}
esp_err_t eg_automation_manage_read(void *ctx,const uint8_t *q,size_t n,eg_management_value_t *out)
{
    eg_automation_t *m=ctx;
    if(!out||!q||n!=3)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    if(!m||!m->initialized)return ESP_ERR_INVALID_STATE;
    uint8_t *p=out->bytes;uint16_t id=(uint16_t)get(q+1,2);
    eg_automation_rule_t r;
    if(q[0]==EG_AUTO_READ_LIST){
        if(id)return ESP_ERR_INVALID_ARG;
        p[0]=m->enabled;p[1]=m->started;p[2]=m->quarantined;p[3]=m->count;
        for(size_t i=0;i<m->count;++i)if(eg_automation_at(m,i,&r))put(p+4+2*i,r.id,2);
        out->length=(uint8_t)(4+2*m->count);return ESP_OK;
    }
    if(q[0]>EG_AUTO_READ_STATUS||!id)return ESP_ERR_INVALID_ARG;
    if(q[0]==EG_AUTO_READ_STATUS){
        eg_automation_status_t s;
        if(!eg_automation_status(m,id,&s))return ESP_ERR_NOT_FOUND;
        p[0]=s.state;p[1]=s.enabled;p[2]=s.global_enabled;p[3]=s.quarantined;
        put(p+4,s.due_us,8);put(p+12,s.token,4);put(p+16,(uint32_t)s.error,4);
        put(p+20,s.tool_token,4);put(p+24,s.timeout_us,8);p[32]=s.last.outcome;
        p[33]=s.last.result.type;put(p+34,s.last.result.value,4);
        put(p+38,s.last.token,4);put(p+42,(uint32_t)s.last.error,4);
        put(p+46,(uint32_t)s.last.cleanup_error,4);out->length=50;return ESP_OK;
    }
    if(!eg_automation_read(m,id,&r))return ESP_ERR_NOT_FOUND;
    if(q[0]==EG_AUTO_READ_RULE){meta(&r,p);out->length=EG_AUTO_META_BYTES;}
    else{
        /* Return only text referenced by valid arguments, no stale bytes. */
        for(unsigned i=0;i<r.argument_count;++i)if(r.arguments[i].type==EG_TOOL_VALUE_TEXT){
            size_t off=r.arguments[i].value;memcpy(p+off,r.text+off,strlen(r.text+off)+1);
        }
        out->length=EG_TOOL_TEXT_LIMIT+1;
    }
    return ESP_OK;
}
esp_err_t eg_automation_manage_put(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    eg_automation_t *m=ctx;
    if(!out||!p||n!=EG_AUTO_META_BYTES||p[9]||p[10]>EG_TOOL_ARG_LIMIT)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    if(!writable(m))return ESP_ERR_INVALID_STATE;
    eg_automation_rule_t r={.id=(uint16_t)get(p,2),.tool_id=(uint16_t)get(p+2,2),
        .timeout_s=(uint16_t)get(p+4,2),.utc_minute=(uint16_t)get(p+6,2),
        .trigger=p[8],.argument_count=p[10],.weekdays=p[11],
        .event_type=p[12],.event_source=p[13],.event_detail=p[14],.event_op=p[15],
        .initial_delay_s=get(p+16,4),.interval_s=get(p+20,4),.required_ready=get(p+24,4)};
    uint32_t v=get(p+28,4);r.event_value=v<=INT32_MAX?(int32_t)v:-1-(int32_t)(UINT32_MAX-v);
    const eg_tool_descriptor_t *d=eg_tools_find(m->tools,r.tool_id);
    if(!d||!d->ops||!(d->flags&EG_TOOL_BACKGROUND))return ESP_ERR_NOT_SUPPORTED;
    eg_automation_rule_t prior;
    if(eg_automation_read(m,r.id,&prior)){
        if(prior.enabled)return ESP_ERR_INVALID_STATE;
        if(prior.tool_id==r.tool_id)memcpy(r.text,prior.text,sizeof(r.text));
    }
    for(unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i){
        r.arguments[i].type=i<r.argument_count?d->ops->argument_types[i]:0;
        r.arguments[i].value=get(p+32+4*i,4);
    }
    memcpy(r.name,p+40,sizeof(r.name));
    return eg_automation_put(m,&r);
}
esp_err_t eg_automation_manage_text(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    if(!out||!p||n!=EG_AUTO_TEXT_BYTES)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};eg_automation_t *m=ctx;
    if(!writable(m))return ESP_ERR_INVALID_STATE;
    eg_automation_rule_t r;if(!eg_automation_read(m,(uint16_t)get(p,2),&r))return ESP_ERR_NOT_FOUND;
    if(r.enabled)return ESP_ERR_INVALID_STATE;
    memcpy(r.text,p+2,sizeof(r.text));return eg_automation_put(m,&r);
}
esp_err_t eg_automation_manage_command(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    if(!out||!p||n!=EG_AUTO_COMMAND_BYTES)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};eg_automation_t *m=ctx;
    if(!writable(m))return ESP_ERR_INVALID_STATE;
    uint16_t id=(uint16_t)get(p+1,2);uint32_t value=get(p+3,4);
    switch(p[0]){
    case EG_AUTO_CMD_GLOBAL:if(!id&&value<=1)return eg_automation_set_enabled(m,value!=0);break;
    case EG_AUTO_CMD_ENABLE:if(id&&value<=1)return eg_automation_set_rule_enabled(m,id,value!=0);break;
    case EG_AUTO_CMD_REMOVE:if(id&&!value)return eg_automation_remove(m,id);break;
    case EG_AUTO_CMD_ARM:
        if(id&&value<=EG_AUTOMATION_MAX_DELAY_S){
            uint64_t now=eg_system_uptime_us(),delta=(uint64_t)value*UINT64_C(1000000);
            uint64_t base=now<m->boot_ready_us?m->boot_ready_us:now;
              if(delta<UINT64_MAX-base)return eg_automation_arm(m,id,now,base+delta);
        }break;
    case EG_AUTO_CMD_CANCEL:if(!id&&value)return eg_automation_cancel_run(m,value);break;
    default:break;
    }
    return ESP_ERR_INVALID_ARG;
}
