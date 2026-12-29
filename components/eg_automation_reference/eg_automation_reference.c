#include "eg_automation_reference.h"
#include "eg_reference_tools.h"
#include <string.h>
esp_err_t eg_automation_reference_install(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    if(!p||!out||n!=3||p[2]>2)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};eg_automation_t *m=ctx;
    if(!m||!m->initialized||!m->started||m->quarantined)return ESP_ERR_INVALID_STATE;
    uint16_t id=(uint16_t)(p[0]|((uint16_t)p[1]<<8));
    if(!id)return ESP_ERR_INVALID_ARG;
    eg_automation_rule_t r;
    if(eg_automation_read(m,id,&r))return ESP_ERR_INVALID_STATE;
    const eg_tool_descriptor_t *d=eg_tools_find(m->tools,EG_REF_WAIT);
    if(!d||d->ops!=&eg_ref_wait_ops||d->context||d->required||d->may_be_inactive||
       !(d->flags&EG_TOOL_BACKGROUND))return ESP_ERR_NOT_SUPPORTED;
    r=(eg_automation_rule_t){.id=id,.tool_id=EG_REF_WAIT,.timeout_s=2,.argument_count=1,
        .arguments={{.type=EG_TOOL_VALUE_U32,.value=25}}};
    switch(p[2]){
    case 0:r.trigger=EG_AUTOMATION_MANUAL;strcpy(r.name,"Manual wait");break;
    case 1:r.trigger=EG_AUTOMATION_BOOT;r.initial_delay_s=3;strcpy(r.name,"Boot wait");break;
    case 2:r.trigger=EG_AUTOMATION_INTERVAL;r.initial_delay_s=5;r.interval_s=60;strcpy(r.name,"Interval wait");break;
    default:return ESP_ERR_INVALID_ARG;
    }
    return eg_automation_put(m,&r);
}
