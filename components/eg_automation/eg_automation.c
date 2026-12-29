#include "eg_automation.h"
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_automation_t)<=1536,"automation resident budget");
_Static_assert(sizeof(eg_automation_rule_t)<=100,"automation definition budget");
#endif
_Static_assert(EG_AUTOMATION_LIMIT<EG_AUTOMATION_NONE,"automation slot index");

static bool mutable(const eg_automation_t *m)
{return m&&m->initialized&&!m->tools->busy&&!m->tools->closing&&!(m->events&&m->events->dispatching);}
static bool ready(const eg_automation_t *m)
{
    return m&&m->initialized&&m->tools&&m->tools->initialized&&m->tools->binding&&
        (m->caps->ready&(EG_CAP_AUTOMATION|EG_CAP_TOOLS))==(EG_CAP_AUTOMATION|EG_CAP_TOOLS);
}
static uint8_t index_of(const eg_automation_t *m,uint16_t id)
{
    if(m&&m->initialized&&id)
        for(uint8_t i=0;i<EG_AUTOMATION_LIMIT;++i)if(m->slots[i].rule.id==id)return i;
    return EG_AUTOMATION_NONE;
}
static bool printable(const char *s,size_t size,bool nonempty)
{
    if(nonempty&&!s[0])return false;
    for(size_t i=0;i<size;++i){
        unsigned char c=(unsigned char)s[i];
        if(!c)return true;
        if(c<32||c>126)return false;
    }
    return false;
}
static bool valid_rule(const eg_automation_t *m,const eg_automation_rule_t *r)
{
    if(!r||!r->id||!r->tool_id||r->enabled>1||r->trigger!=EG_AUTOMATION_MANUAL||
        r->argument_count>EG_TOOL_ARG_LIMIT||!printable(r->name,sizeof(r->name),true))return false;
    const eg_tool_descriptor_t *d=eg_tools_find(m->tools,r->tool_id);
    if(!d||!d->ops)return false;
    for(unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i){
        const eg_automation_argument_t *a=&r->arguments[i];
        const uint8_t type=d->ops->argument_types[i];
        if(i>=r->argument_count){if(type||a->type||a->value)return false;continue;}
        if(!type||type!=a->type||type>EG_TOOL_VALUE_TEXT)return false;
        if(type==EG_TOOL_VALUE_BOOL&&a->value>1)return false;
        if(type==EG_TOOL_VALUE_TEXT&&(a->value>=sizeof(r->text)||
            !printable(r->text+a->value,sizeof(r->text)-a->value,false)))return false;
    }
    return true;
}
static void disarm(eg_automation_slot_t *s)
{
    if(s->state==EG_AUTO_ARMED||s->state==EG_AUTO_PENDING){
        s->state=EG_AUTO_IDLE;s->due_us=EG_AUTOMATION_NO_DEADLINE;
    }
}
static bool clock_ok(const eg_automation_t *m,uint64_t now)
{return now!=EG_AUTOMATION_NO_DEADLINE&&now>=m->last_now;}

esp_err_t eg_automation_init(eg_automation_t *m,eg_tools_t *tools,eg_capabilities_t *caps,const eg_event_bus_t *events)
{
    if(!m||!tools||!caps)return ESP_ERR_INVALID_ARG;
    if(m->initialized||!tools->initialized||!tools->binding||!tools->binding->background||
        tools->capabilities!=caps||!(caps->ready&EG_CAP_TOOLS)||
        !(caps->compiled&EG_CAP_AUTOMATION)||(caps->ready&EG_CAP_AUTOMATION)||
        (events&&events->dispatching)||tools->binding->events!=events)return ESP_ERR_INVALID_STATE;
    if(!eg_capabilities_set_ready(caps,EG_CAP_AUTOMATION,true))return ESP_ERR_INVALID_STATE;
    uint32_t sequence=m->sequence;
    memset(m,0,sizeof(*m));
    m->tools=tools;m->caps=caps;m->events=events;m->sequence=sequence;
    m->active=EG_AUTOMATION_NONE;m->initialized=true;
    return ESP_OK;
}
esp_err_t eg_automation_shutdown(eg_automation_t *m)
{
    if(!m)return ESP_ERR_INVALID_ARG;
    if(!m->initialized)return ESP_OK;
    if(!mutable(m)||m->active!=EG_AUTOMATION_NONE)return ESP_ERR_INVALID_STATE;
    if(!eg_capabilities_set_ready(m->caps,EG_CAP_AUTOMATION,false))return ESP_ERR_INVALID_STATE;
    uint32_t sequence=m->sequence;
    memset(m,0,sizeof(*m));m->sequence=sequence;
    return ESP_OK;
}
size_t eg_automation_count(const eg_automation_t *m)
{return m&&m->initialized?m->count:0;}
bool eg_automation_read(const eg_automation_t *m,uint16_t id,eg_automation_rule_t *out)
{
    if(!out)return false;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE){memset(out,0,sizeof(*out));return false;}
    *out=m->slots[i].rule;return true;
}
bool eg_automation_at(const eg_automation_t *m,size_t ordinal,eg_automation_rule_t *out)
{
    if(!out)return false;
    if(m&&m->initialized&&ordinal<m->count)
        for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)
            if(m->slots[i].rule.id&&ordinal--==0){*out=m->slots[i].rule;return true;}
    memset(out,0,sizeof(*out));return false;
}
bool eg_automation_status(const eg_automation_t *m,uint16_t id,eg_automation_status_t *out)
{
    if(!out)return false;
    *out=(eg_automation_status_t){.due_us=EG_AUTOMATION_NO_DEADLINE};
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return false;
    const eg_automation_slot_t *s=&m->slots[i];
    out->id=id;out->token=s->token;out->error=s->error;out->state=s->state;out->due_us=s->due_us;
    out->enabled=s->rule.enabled!=0;out->global_enabled=m->enabled;return true;
}
esp_err_t eg_automation_put(eg_automation_t *m,const eg_automation_rule_t *rule)
{
    if(!mutable(m)||!ready(m))return ESP_ERR_INVALID_STATE;
    if(!valid_rule(m,rule))return ESP_ERR_INVALID_ARG;
    uint8_t i=index_of(m,rule->id);
    if(i!=EG_AUTOMATION_NONE&&i==m->active)return ESP_ERR_INVALID_STATE;
    if(i==EG_AUTOMATION_NONE){
        for(i=0;i<EG_AUTOMATION_LIMIT&&m->slots[i].rule.id;++i){}
        if(i==EG_AUTOMATION_LIMIT)return ESP_ERR_NO_MEM;
        ++m->count;
    }
    /* Copy before clearing runtime, including when source aliases slot. */
    eg_automation_rule_t copy=*rule;
    m->slots[i]=(eg_automation_slot_t){.rule=copy,.due_us=EG_AUTOMATION_NO_DEADLINE};
    return ESP_OK;
}
esp_err_t eg_automation_remove(eg_automation_t *m,uint16_t id)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return ESP_ERR_NOT_FOUND;
    if(i==m->active)return ESP_ERR_INVALID_STATE;
    memset(&m->slots[i],0,sizeof(m->slots[i]));--m->count;return ESP_OK;
}
esp_err_t eg_automation_set_enabled(eg_automation_t *m,bool enabled)
{
    if(!mutable(m)||(enabled&&!ready(m)))return ESP_ERR_INVALID_STATE;
    m->enabled=enabled;
    if(!enabled)for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)disarm(&m->slots[i]);
    return ESP_OK;
}
esp_err_t eg_automation_set_rule_enabled(eg_automation_t *m,uint16_t id,bool enabled)
{
    if(!mutable(m)||(enabled&&!ready(m)))return ESP_ERR_INVALID_STATE;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return ESP_ERR_NOT_FOUND;
    eg_automation_slot_t *s=&m->slots[i];
    s->rule.enabled=(uint8_t)enabled;if(!enabled)disarm(s);
    return ESP_OK;
}
esp_err_t eg_automation_arm(eg_automation_t *m,uint16_t id,uint64_t now,uint64_t due)
{
    if(!mutable(m)||!ready(m)||!m->enabled||m->sequence==UINT32_MAX)return ESP_ERR_INVALID_STATE;
    if(!clock_ok(m,now)||due<now||due==EG_AUTOMATION_NO_DEADLINE)return ESP_ERR_INVALID_ARG;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return ESP_ERR_NOT_FOUND;
    eg_automation_slot_t *s=&m->slots[i];
    if(!s->rule.enabled)return ESP_ERR_INVALID_STATE;
    m->last_now=now;
    if(s->state==EG_AUTO_ARMED||s->state==EG_AUTO_PENDING||s->state==EG_AUTO_CLAIMED)return ESP_OK;
    s->due_us=due;s->state=EG_AUTO_ARMED;s->token=0;s->error=ESP_OK;
    return ESP_OK;
}
esp_err_t eg_automation_pump(eg_automation_t *m,uint64_t now)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    if(!clock_ok(m,now))return ESP_ERR_INVALID_ARG;
    m->last_now=now;
    if(!ready(m)){
        for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)disarm(&m->slots[i]);
        return ESP_ERR_INVALID_STATE;
    }
    if(!m->enabled)return ESP_OK;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        eg_automation_slot_t *s=&m->slots[i];
        if(s->rule.enabled&&s->state==EG_AUTO_ARMED&&s->due_us<=now)s->state=EG_AUTO_PENDING;
    }
    return ESP_OK;
}
uint64_t eg_automation_next_due(const eg_automation_t *m)
{
    uint64_t due=EG_AUTOMATION_NO_DEADLINE;
    if(!ready(m)||!m->enabled)return due;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        const eg_automation_slot_t *s=&m->slots[i];
        if(!s->rule.enabled)continue;
        if(s->state==EG_AUTO_PENDING&&m->active==EG_AUTOMATION_NONE&&m->sequence!=UINT32_MAX)return 0;
        if(s->state==EG_AUTO_ARMED&&s->due_us<due)due=s->due_us;
    }
    return due;
}
esp_err_t eg_automation_claim(eg_automation_t *m,eg_automation_rule_t *out,uint32_t *token)
{
    if(token)*token=0;
    if(!token||!out)return ESP_ERR_INVALID_ARG;
    memset(out,0,sizeof(*out));
    if(!mutable(m)||!ready(m)||!m->enabled||m->active!=EG_AUTOMATION_NONE||m->sequence==UINT32_MAX)
        return ESP_ERR_INVALID_STATE;
    for(unsigned n=0;n<EG_AUTOMATION_LIMIT;++n){
        uint8_t i=(uint8_t)((m->cursor+n)%EG_AUTOMATION_LIMIT);
        eg_automation_slot_t *s=&m->slots[i];
        if(!s->rule.enabled||s->state!=EG_AUTO_PENDING)continue;
        m->cursor=(uint8_t)((i+1)%EG_AUTOMATION_LIMIT);m->active=i;
        s->state=EG_AUTO_CLAIMED;s->token=++m->sequence;s->due_us=EG_AUTOMATION_NO_DEADLINE;
        *out=s->rule;*token=s->token;
        if(m->sequence==UINT32_MAX)for(size_t j=0;j<EG_AUTOMATION_LIMIT;++j)disarm(&m->slots[j]);
        return ESP_OK;
    }
    return ESP_ERR_NOT_FOUND;
}
esp_err_t eg_automation_finish(eg_automation_t *m,uint32_t token,esp_err_t error)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    if(!token||m->active==EG_AUTOMATION_NONE||m->slots[m->active].token!=token)return ESP_ERR_NOT_FOUND;
    eg_automation_slot_t *s=&m->slots[m->active];
    s->error=error;s->state=error?EG_AUTO_FAILED:EG_AUTO_COMPLETED;m->active=EG_AUTOMATION_NONE;
    return ESP_OK;
}
bool eg_automation_quiescent(const eg_automation_t *m)
{
    if(!m||!m->initialized||m->active!=EG_AUTOMATION_NONE)return false;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)
        if(m->slots[i].state==EG_AUTO_ARMED||m->slots[i].state==EG_AUTO_PENDING)return false;
    return true;
}
