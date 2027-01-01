#include "eg_automation.h"
#ifdef EG_LIMIT_AUTOMATION_MAX
#include "eg_workload.h"
#endif
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_automation_t)<=1360,"automation resident budget");
_Static_assert(sizeof(eg_automation_slot_t)<=160,"automation slot budget");
_Static_assert(sizeof(eg_automation_rule_t)<=128,"automation definition budget");
#endif
_Static_assert(EG_AUTOMATION_LIMIT<=8,"automation event latch mask");

static bool mutable(const eg_automation_t *m)
{return m&&m->initialized&&!m->tools->busy&&!m->tools->closing&&!(m->events&&m->events->dispatching);}
static bool ready(const eg_automation_t *m)
{
    return m&&m->initialized&&!m->quarantined&&m->tools&&m->tools->initialized&&m->tools->binding&&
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
    if(!r||!r->id||!r->tool_id||r->enabled>1||r->trigger>EG_AUTOMATION_EVENT||
        r->timeout_s>EG_AUTOMATION_MAX_TIMEOUT_S||r->argument_count>EG_TOOL_ARG_LIMIT||!printable(r->name,sizeof(r->name),true))return false;
    if(r->initial_delay_s>EG_AUTOMATION_MAX_DELAY_S||r->interval_s>EG_AUTOMATION_MAX_DELAY_S||
        (r->required_ready&~EG_CAP_KNOWN_MASK))return false;
    if(r->trigger==EG_AUTOMATION_EVENT){
        if(r->event_type<EG_EVENT_MANAGER_STATE||r->event_type>EG_EVENT_POWER_POLICY||
            r->event_op>EG_AUTO_EVENT_GE||(!r->event_op&&r->event_value))return false;
    }else if(r->event_type||r->event_source||r->event_detail||r->event_op||r->event_value)return false;
    if(r->trigger==EG_AUTOMATION_CALENDAR){
        if(r->initial_delay_s||r->interval_s||r->utc_minute>=1440||!r->weekdays||(r->weekdays&0x80))return false;
    }else{
        if(r->utc_minute||r->weekdays)return false;
        if(r->trigger==EG_AUTOMATION_INTERVAL){if(!r->interval_s)return false;}
        else if(r->trigger!=EG_AUTOMATION_EVENT&&r->interval_s)return false;
        if(r->trigger==EG_AUTOMATION_MANUAL&&r->initial_delay_s)return false;
        if(r->trigger==EG_AUTOMATION_DELAYED&&!r->initial_delay_s)return false;
    }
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
static void deactivate(eg_automation_slot_t *s)
{
    disarm(s);
    s->activated=false;s->exhausted=false;
}
static uint64_t add_deadline(uint64_t now,uint64_t delta)
{return delta<EG_AUTOMATION_NO_DEADLINE-now?now+delta:EG_AUTOMATION_NO_DEADLINE;}
static void schedule(eg_automation_slot_t *s,uint64_t due)
{
    if(due==EG_AUTOMATION_NO_DEADLINE){s->exhausted=true;return;}
    s->due_us=due;s->state=EG_AUTO_ARMED;
}
static bool occupied(const eg_automation_slot_t *s)
{return s->state==EG_AUTO_ARMED||s->state==EG_AUTO_PENDING||s->state==EG_AUTO_CLAIMED;}
static void activate(eg_automation_t *m,eg_automation_slot_t *s,uint64_t now)
{
    if(!s->rule.id||!s->rule.enabled||s->activated||s->exhausted||occupied(s))return;
    s->activated=true;
    uint64_t base=now<m->boot_ready_us?m->boot_ready_us:now;
    schedule(s,add_deadline(base,(uint64_t)s->rule.initial_delay_s*UINT64_C(1000000)));
}
static bool conditions(const eg_automation_t *m,const eg_automation_rule_t *r)
{return (r->required_ready&~m->caps->ready)==0;}
static bool event_matches(const eg_automation_rule_t *r,const eg_event_t *e)
{
    if(r->event_type!=e->type||
        (r->event_source!=EG_AUTOMATION_EVENT_ANY&&r->event_source!=e->source)||
        (r->event_detail!=EG_AUTOMATION_EVENT_ANY&&r->event_detail!=e->detail))return false;
    switch(r->event_op){
        case EG_AUTO_EVENT_ANY:return true;
        case EG_AUTO_EVENT_EQ:return e->value==r->event_value;
        case EG_AUTO_EVENT_NE:return e->value!=r->event_value;
        case EG_AUTO_EVENT_LT:return e->value<r->event_value;
        case EG_AUTO_EVENT_LE:return e->value<=r->event_value;
        case EG_AUTO_EVENT_GT:return e->value>r->event_value;
        case EG_AUTO_EVENT_GE:return e->value>=r->event_value;
        default:return false;
    }
}
/* Single existing bus subscriber: no invocation, scheduling, posting,
 * subscriptions, borrowed event storage or hardware access in callback. */
static void observe_event(const eg_event_t *e,void *context)
{
    eg_automation_t *m=context;
    bool accept=m->started&&m->enabled&&ready(m)&&m->sequence!=UINT32_MAX;
    for(uint8_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        eg_automation_slot_t *s=&m->slots[i];
        if(!s->rule.id||s->rule.trigger!=EG_AUTOMATION_EVENT)continue;
        if(s->ignore_events){--s->ignore_events;continue;}
        if(accept&&s->rule.enabled&&!s->exhausted&&!occupied(s)&&conditions(m,&s->rule)&&event_matches(&s->rule,e))
            m->event_latches|=(uint8_t)(1u<<i);
    }
}
static void event_boundary(eg_automation_t *m,uint8_t i)
{
    m->event_latches&=(uint8_t)~(1u<<i);
    m->slots[i].ignore_events=m->events?m->events->count:0;
}
static esp_err_t event_subscription(eg_automation_t *m,bool old_event,bool new_event)
{
    if(old_event==new_event)return ESP_OK;
    if(new_event){
        if(!m->events)return ESP_ERR_NOT_SUPPORTED;
        if(!m->event_count&&!eg_events_subscribe(m->events,EG_EVENT_ANY,observe_event,m))return ESP_ERR_NO_MEM;
        ++m->event_count;
    }else{
        if(m->event_count==1&&!eg_events_unsubscribe(m->events,EG_EVENT_ANY,observe_event,m))
            return ESP_ERR_INVALID_STATE;
        --m->event_count;
    }
    return ESP_OK;
}
static bool clock_ok(const eg_automation_t *m,uint64_t now)
{return now!=EG_AUTOMATION_NO_DEADLINE&&now>=m->last_now;}

static esp_err_t reconcile(eg_automation_t *,uint64_t now);

esp_err_t eg_automation_init(eg_automation_t *m,eg_tools_t *tools,eg_capabilities_t *caps,eg_event_bus_t *events)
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
    m->active=EG_AUTOMATION_NONE;m->timeout_us=EG_AUTOMATION_NO_DEADLINE;m->initialized=true;
    return ESP_OK;
}
esp_err_t eg_automation_shutdown(eg_automation_t *m)
{
    if(!m)return ESP_ERR_INVALID_ARG;
    if(!m->initialized)return ESP_OK;
    if(!mutable(m)||m->quarantined)return ESP_ERR_INVALID_STATE;
    if(m->tool_token){
        m->cancel_requested=true;
        esp_err_t e=reconcile(m,m->last_now);if(e)return e;
    }
    if(m->active!=EG_AUTOMATION_NONE||m->quarantined)return ESP_ERR_INVALID_STATE;
    if(m->event_count&&!eg_events_unsubscribe(m->events,EG_EVENT_ANY,observe_event,m))return ESP_ERR_INVALID_STATE;
    m->event_count=0;m->event_latches=0;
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
    *out=(eg_automation_status_t){.due_us=EG_AUTOMATION_NO_DEADLINE,.timeout_us=EG_AUTOMATION_NO_DEADLINE};
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return false;
    const eg_automation_slot_t *s=&m->slots[i];
    out->id=id;out->state=s->state;
    if(s->state==EG_AUTO_CLAIMED)out->token=m->sequence;
    else if(s->state==EG_AUTO_COMPLETED||s->state==EG_AUTO_FAILED){
        out->token=s->last.token;out->error=s->last.error?s->last.error:s->last.cleanup_error;
    }out->due_us=occupied(s)?s->due_us:EG_AUTOMATION_NO_DEADLINE;
    out->enabled=s->rule.enabled!=0;out->global_enabled=m->enabled;out->quarantined=m->quarantined;
    out->last=s->last;
    if(i==m->active&&m->tool_token){out->tool_token=m->tool_token;out->timeout_us=m->timeout_us;}
    return true;
}
esp_err_t eg_automation_put(eg_automation_t *m,const eg_automation_rule_t *rule)
{
    if(!mutable(m)||!ready(m))return ESP_ERR_INVALID_STATE;
    if(!valid_rule(m,rule))return ESP_ERR_INVALID_ARG;
    uint8_t i=index_of(m,rule->id);
    if(i!=EG_AUTOMATION_NONE&&i==m->active)return ESP_ERR_INVALID_STATE;
    if(i==EG_AUTOMATION_NONE){
#ifdef EG_LIMIT_AUTOMATION_MAX
        /* Restore the persisted catalog before applying live admission limits. */
        if(m->started && m->count>=EG_WORK_ALLOWANCE(AUTOMATION,EG_AUTOMATION_LIMIT,
                                                     EG_RESOURCE_COUNT,eg_work_pressure())){
            eg_work_refused(EG_REFUSE_AUTOMATION);
            return ESP_ERR_NO_MEM;
        }
#endif
        for(i=0;i<EG_AUTOMATION_LIMIT&&m->slots[i].rule.id;++i){}
        if(i==EG_AUTOMATION_LIMIT)return ESP_ERR_NO_MEM;
    }
    bool existing=m->slots[i].rule.id!=0;
    esp_err_t err=event_subscription(m,existing&&m->slots[i].rule.trigger==EG_AUTOMATION_EVENT,
        rule->trigger==EG_AUTOMATION_EVENT);
    if(err)return err;
    if(!existing)++m->count;
    /* Copy before clearing runtime, including when source aliases slot. */
    eg_automation_rule_t copy=*rule;
    /* Retain only validated, referenced text; never expose unused bytes. */
    memset(copy.text,0,sizeof(copy.text));
    for(unsigned a=0;a<copy.argument_count;++a){
        if(copy.arguments[a].type!=EG_TOOL_VALUE_TEXT)continue;
        size_t offset=copy.arguments[a].value;
        memcpy(copy.text+offset,rule->text+offset,strlen(rule->text+offset)+1);
    }
    m->slots[i]=(eg_automation_slot_t){.rule=copy,.due_us=EG_AUTOMATION_NO_DEADLINE};
    event_boundary(m,i);
    return ESP_OK;
}
esp_err_t eg_automation_remove(eg_automation_t *m,uint16_t id)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return ESP_ERR_NOT_FOUND;
    if(i==m->active)return ESP_ERR_INVALID_STATE;
    esp_err_t err=event_subscription(m,m->slots[i].rule.trigger==EG_AUTOMATION_EVENT,false);
    if(err)return err;
    event_boundary(m,i);
    memset(&m->slots[i],0,sizeof(m->slots[i]));--m->count;return ESP_OK;
}
esp_err_t eg_automation_set_enabled(eg_automation_t *m,bool enabled)
{
    if(!mutable(m)||(enabled&&!ready(m)))return ESP_ERR_INVALID_STATE;
    if(m->enabled!=enabled)for(uint8_t i=0;i<EG_AUTOMATION_LIMIT;++i)event_boundary(m,i);
    m->enabled=enabled;
    if(!enabled){
        if(m->tool_token)m->cancel_requested=true;
        for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)deactivate(&m->slots[i]);
    }
    return ESP_OK;
}
esp_err_t eg_automation_set_rule_enabled(eg_automation_t *m,uint16_t id,bool enabled)
{
    if(!mutable(m)||(enabled&&!ready(m)))return ESP_ERR_INVALID_STATE;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return ESP_ERR_NOT_FOUND;
    eg_automation_slot_t *s=&m->slots[i];
    if(s->rule.enabled!=(uint8_t)enabled)event_boundary(m,i);
    s->rule.enabled=(uint8_t)enabled;
    if(!enabled){
        if(m->tool_token&&i==m->active)m->cancel_requested=true;
        deactivate(s);
    }
    return ESP_OK;
}
esp_err_t eg_automation_arm(eg_automation_t *m,uint16_t id,uint64_t now,uint64_t due)
{
    if(!mutable(m)||!ready(m)||!m->enabled||m->sequence==UINT32_MAX)return ESP_ERR_INVALID_STATE;
    if(!clock_ok(m,now)||due<now||due==EG_AUTOMATION_NO_DEADLINE)return ESP_ERR_INVALID_ARG;
    uint8_t i=index_of(m,id);
    if(i==EG_AUTOMATION_NONE)return ESP_ERR_NOT_FOUND;
    eg_automation_slot_t *s=&m->slots[i];
    if(!s->rule.enabled||s->rule.trigger!=EG_AUTOMATION_MANUAL)return ESP_ERR_INVALID_STATE;
    m->last_now=now;
    if(s->state==EG_AUTO_ARMED||s->state==EG_AUTO_PENDING||s->state==EG_AUTO_CLAIMED)return ESP_OK;
    s->due_us=due;s->state=EG_AUTO_ARMED;
    return ESP_OK;
}
esp_err_t eg_automation_start(eg_automation_t *m,uint64_t now)
{
    if(!mutable(m)||!ready(m)||m->started||m->sequence==UINT32_MAX)return ESP_ERR_INVALID_STATE;
    if(!clock_ok(m,now)||add_deadline(now,EG_AUTOMATION_BOOT_GRACE_US)==EG_AUTOMATION_NO_DEADLINE)
        return ESP_ERR_INVALID_ARG;
    m->last_now=now;m->boot_ready_us=now+EG_AUTOMATION_BOOT_GRACE_US;m->started=true;
    for(uint8_t i=0;i<EG_AUTOMATION_LIMIT;++i)event_boundary(m,i);
    if(m->enabled)for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        eg_automation_slot_t *s=&m->slots[i];
        if(s->rule.trigger==EG_AUTOMATION_BOOT||s->rule.trigger==EG_AUTOMATION_DELAYED||
            s->rule.trigger==EG_AUTOMATION_INTERVAL)activate(m,s,now);
    }
    return ESP_OK;
}

#define MINUTE_US UINT64_C(60000000)
#define UTC_TOLERANCE_US UINT64_C(2000000)
static bool matches(const eg_automation_rule_t *r,uint32_t minute)
{
    return minute%1440==r->utc_minute&&(r->weekdays&(1u<<((minute/1440+4)%7)));
}
/* Search strictly after the observed/high-water minute: at most 7 dates. */
static uint64_t calendar_due(const eg_automation_t *m,const eg_automation_rule_t *r,uint64_t now)
{
    uint32_t minute=m->utc_floor_minute;
    uint32_t day=minute/1440;
    for(unsigned i=0;i<=7;++i){
        uint32_t candidate=(day+i)*1440+r->utc_minute;
        if(candidate<=minute||!matches(r,candidate))continue;
        uint64_t epoch=(uint64_t)candidate*MINUTE_US;
        if(epoch>=EG_AUTOMATION_UTC_END_US)return EG_AUTOMATION_NO_DEADLINE;
        uint64_t due=add_deadline(now,epoch-m->utc_us);
        if(due>=m->boot_ready_us)return due;
    }
    return EG_AUTOMATION_NO_DEADLINE;
}
static void calendars(eg_automation_t *m,uint64_t now,uint64_t utc)
{
    bool valid=utc>=EG_AUTOMATION_UTC_MIN_US&&utc<EG_AUTOMATION_UTC_END_US;
    bool continuous=false;
    if(valid&&m->utc_us&&utc>=m->utc_us){
        uint64_t elapsed=now-m->utc_sample_us,wall=utc-m->utc_us;
        continuous=(elapsed>wall?elapsed-wall:wall-elapsed)<=UTC_TOLERANCE_US;
    }
    uint32_t minute=valid?(uint32_t)(utc/MINUTE_US):0;
    bool new_minute=minute>m->utc_floor_minute;
    bool fire=continuous&&new_minute&&now>=m->boot_ready_us;
    if(new_minute)m->utc_floor_minute=minute;
    m->utc_us=valid?utc:0;m->utc_sample_us=now;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        eg_automation_slot_t *s=&m->slots[i];
        if(!s->rule.id||s->rule.trigger!=EG_AUTOMATION_CALENDAR||s->state==EG_AUTO_CLAIMED)continue;
        if(!valid||!m->enabled||!s->rule.enabled||!continuous||new_minute)disarm(s);
        if(!valid||!m->enabled||!s->rule.enabled){s->activated=false;continue;}
        s->activated=true;
        if(fire&&matches(&s->rule,minute)){
            s->state=EG_AUTO_PENDING;s->due_us=now;
        }else if(s->state!=EG_AUTO_PENDING){
            uint64_t due=calendar_due(m,&s->rule,now);
            if(due==EG_AUTOMATION_NO_DEADLINE)disarm(s);else schedule(s,due);
        }
    }
}
esp_err_t eg_automation_pump_time(eg_automation_t *m,uint64_t now,uint64_t utc)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    if(!clock_ok(m,now))return ESP_ERR_INVALID_ARG;
    if(utc&&(utc<EG_AUTOMATION_UTC_MIN_US||utc>=EG_AUTOMATION_UTC_END_US)){
        if(m->started)calendars(m,now,0);
        m->last_now=now;return ESP_ERR_INVALID_ARG;
    }
    m->last_now=now;
    if(!ready(m)){
        for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)deactivate(&m->slots[i]);
        m->utc_us=0;m->event_latches=0;
        if(m->tool_token)m->cancel_requested=true;
        return ESP_ERR_INVALID_STATE;
    }
    if(m->sequence==UINT32_MAX)return ESP_OK;
    if(m->started)calendars(m,now,utc);
    if(!m->enabled)return ESP_OK;
    uint8_t latched=m->event_latches;m->event_latches=0;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        eg_automation_slot_t *s=&m->slots[i];
        if(!s->rule.id||!s->rule.enabled||s->rule.trigger==EG_AUTOMATION_CALENDAR)continue;
        if(s->rule.trigger==EG_AUTOMATION_EVENT&&(latched&(1u<<i))&&!occupied(s)&&
            conditions(m,&s->rule)&&(s->due_us==EG_AUTOMATION_NO_DEADLINE||now>=s->due_us)){
            uint64_t base=now<m->boot_ready_us?m->boot_ready_us:now;
            schedule(s,add_deadline(base,(uint64_t)s->rule.initial_delay_s*UINT64_C(1000000)));
        }
        if(m->started){
            if(s->rule.trigger==EG_AUTOMATION_DELAYED||s->rule.trigger==EG_AUTOMATION_INTERVAL)
                activate(m,s,now);
            /* Wait a full period after completion is observed. Never replay
             * elapsed periods or overlap another occurrence of this rule. */
            if(s->rule.trigger==EG_AUTOMATION_INTERVAL&&s->activated&&!s->exhausted&&
                (s->state==EG_AUTO_COMPLETED||s->state==EG_AUTO_FAILED))
                schedule(s,add_deadline(now,(uint64_t)s->rule.interval_s*UINT64_C(1000000)));
        }
        if(s->state==EG_AUTO_ARMED&&s->due_us<=now)s->state=EG_AUTO_PENDING;
    }
    return ESP_OK;
}
esp_err_t eg_automation_pump(eg_automation_t *m,uint64_t now)
{return eg_automation_pump_time(m,now,0);}
uint64_t eg_automation_next_due(const eg_automation_t *m)
{
    uint64_t due=EG_AUTOMATION_NO_DEADLINE;
    if(m&&m->initialized&&m->tool_token){
        eg_tool_status_t status;
        if(m->cancel_requested||!ready(m)||!m->enabled||
            !eg_tools_query(m->tools,m->tool_token,&status)||status.state!=EG_TOOL_RUNNING)return 0;
        due=m->timeout_us;
    }
    if(!ready(m)||!m->enabled||m->sequence==UINT32_MAX)return due;
    if(m->event_latches)return 0;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i){
        const eg_automation_slot_t *s=&m->slots[i];
        if(!s->rule.id||!s->rule.enabled)continue;
        if(m->started&&m->utc_us&&s->rule.trigger==EG_AUTOMATION_CALENDAR&&!s->activated&&!occupied(s))return 0;
        if(m->started&&!s->exhausted&&!occupied(s)&&
            (((s->rule.trigger==EG_AUTOMATION_DELAYED||s->rule.trigger==EG_AUTOMATION_INTERVAL)&&!s->activated)||
             (s->rule.trigger==EG_AUTOMATION_INTERVAL&&(s->state==EG_AUTO_COMPLETED||s->state==EG_AUTO_FAILED))))
            return 0;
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
        s->state=EG_AUTO_CLAIMED;++m->sequence;s->due_us=EG_AUTOMATION_NO_DEADLINE;
        *out=s->rule;*token=m->sequence;
        if(m->sequence==UINT32_MAX){
            m->event_latches=0;
            for(size_t j=0;j<EG_AUTOMATION_LIMIT;++j)disarm(&m->slots[j]);
        }
        return ESP_OK;
    }
    return ESP_ERR_NOT_FOUND;
}
static void settle(eg_automation_t *m,uint8_t outcome,esp_err_t error,esp_err_t cleanup,eg_tool_result_t result)
{
    eg_automation_slot_t *s=&m->slots[m->active];
    s->last=(eg_automation_result_t){.token=m->sequence,.outcome=outcome,.error=error,.cleanup_error=cleanup};
    if(outcome==EG_AUTO_OUTCOME_SUCCESS)s->last.result=result;
    s->state=outcome==EG_AUTO_OUTCOME_SUCCESS?EG_AUTO_COMPLETED:EG_AUTO_FAILED;
    m->active=EG_AUTOMATION_NONE;m->tool_token=0;m->cancel_requested=false;
    m->timeout_us=EG_AUTOMATION_NO_DEADLINE;
    if(s->rule.trigger==EG_AUTOMATION_CALENDAR)s->activated=false;
    if(s->rule.trigger==EG_AUTOMATION_EVENT){
        uint64_t cooldown=(uint64_t)(s->rule.interval_s?s->rule.interval_s:1)*UINT64_C(1000000);
        s->due_us=add_deadline(m->last_now,cooldown);
        if(s->due_us==EG_AUTOMATION_NO_DEADLINE)s->exhausted=true;
        event_boundary(m,(uint8_t)(s-m->slots));
    }
    if(outcome==EG_AUTO_OUTCOME_CLEANUP_FAILED){
        m->quarantined=true;m->enabled=false;m->event_latches=0;
        for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)deactivate(&m->slots[i]);
        (void)eg_capabilities_set_ready(m->caps,EG_CAP_AUTOMATION,false);
    }
}
esp_err_t eg_automation_finish(eg_automation_t *m,uint32_t token,esp_err_t error)
{
    if(!mutable(m)||m->tool_token)return ESP_ERR_INVALID_STATE;
    if(!token||m->active==EG_AUTOMATION_NONE||m->sequence!=token)return ESP_ERR_NOT_FOUND;
    settle(m,error?EG_AUTO_OUTCOME_FAILED:EG_AUTO_OUTCOME_SUCCESS,error,ESP_OK,(eg_tool_result_t){0});
    return ESP_OK;
}

static bool owned_status(const eg_automation_t *m,eg_tool_status_t *status)
{
    return m->active!=EG_AUTOMATION_NONE&&m->tool_token&&m->tools->binding&&
        eg_tools_query(m->tools,m->tool_token,status)&&status->owner==m->tools->binding->background_owner&&
        status->id==m->slots[m->active].rule.tool_id;
}
static esp_err_t reconcile(eg_automation_t *m,uint64_t now)
{
    eg_tool_status_t status;
    const eg_tool_result_t empty={0};
    if(!owned_status(m,&status)){
        settle(m,EG_AUTO_OUTCOME_LOST,ESP_ERR_NOT_FOUND,ESP_OK,empty);
        return ESP_OK;
    }
    uint8_t reason=EG_AUTO_OUTCOME_NONE;
    if(status.state==EG_TOOL_RUNNING){
        if(m->cancel_requested||!ready(m)||!m->enabled||!m->slots[m->active].rule.enabled)
            reason=EG_AUTO_OUTCOME_CANCELLED;
        else if(now>=m->timeout_us)reason=EG_AUTO_OUTCOME_TIMEOUT;
        if(!reason)return ESP_OK;
        esp_err_t e=eg_tools_cancel_run(m->tools,m->tool_token);
        if(!owned_status(m,&status)){
            settle(m,EG_AUTO_OUTCOME_LOST,ESP_ERR_NOT_FOUND,ESP_OK,empty);
            return ESP_OK;
        }
        if(status.state==EG_TOOL_RUNNING)return e?e:ESP_ERR_INVALID_STATE;
    }
    switch(status.state){
        case EG_TOOL_COMPLETED:
            settle(m,EG_AUTO_OUTCOME_SUCCESS,ESP_OK,ESP_OK,status.result);break;
        case EG_TOOL_FAILED:
            settle(m,EG_AUTO_OUTCOME_FAILED,status.error,ESP_OK,empty);break;
        case EG_TOOL_CANCELLED:
            settle(m,reason==EG_AUTO_OUTCOME_TIMEOUT?reason:EG_AUTO_OUTCOME_CANCELLED,
                reason==EG_AUTO_OUTCOME_TIMEOUT?ESP_ERR_TIMEOUT:ESP_ERR_INVALID_STATE,ESP_OK,empty);break;
        case EG_TOOL_CLEANUP_FAILED:
            settle(m,EG_AUTO_OUTCOME_CLEANUP_FAILED,
                reason==EG_AUTO_OUTCOME_TIMEOUT?ESP_ERR_TIMEOUT:status.error,status.cleanup_error,empty);break;
        default:return ESP_ERR_INVALID_STATE; /* no mutation during tool callback */
    }
    return ESP_OK;
}
esp_err_t eg_automation_cancel_run(eg_automation_t *m,uint32_t token)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    if(!token||!m->tool_token||m->active==EG_AUTOMATION_NONE||m->sequence!=token)
        return ESP_ERR_NOT_FOUND;
    m->cancel_requested=true;return ESP_OK;
}
esp_err_t eg_automation_service(eg_automation_t *m,uint64_t now,uint64_t utc)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    if(!clock_ok(m,now)||now<m->tools->last_now)return ESP_ERR_INVALID_ARG;
    esp_err_t err=eg_automation_pump_time(m,now,utc);
    if(m->tool_token){
        esp_err_t e=reconcile(m,now);
        return e?e:err;
    }
    if(err||!m->enabled||m->sequence==UINT32_MAX)return err;
    if(m->active!=EG_AUTOMATION_NONE)return ESP_ERR_INVALID_STATE;
    eg_automation_rule_t r;uint32_t token;
    err=eg_automation_claim(m,&r,&token);
    if(err==ESP_ERR_NOT_FOUND)return ESP_OK;
    if(err)return err;
    const eg_tool_result_t empty={0};
    if(!conditions(m,&r)){
        settle(m,EG_AUTO_OUTCOME_SKIPPED,ESP_ERR_INVALID_STATE,ESP_OK,empty);return ESP_OK;
    }
    const eg_tool_descriptor_t *d=eg_tools_find(m->tools,r.tool_id);
    if(!d||!d->ops||!(d->flags&EG_TOOL_BACKGROUND)){
        settle(m,EG_AUTO_OUTCOME_SKIPPED,ESP_ERR_NOT_SUPPORTED,ESP_OK,empty);return ESP_OK;
    }
    uint64_t timeout=add_deadline(now,(uint64_t)(r.timeout_s?r.timeout_s:EG_AUTOMATION_DEFAULT_TIMEOUT_S)*UINT64_C(1000000));
    if(timeout==EG_AUTOMATION_NO_DEADLINE){
        settle(m,EG_AUTO_OUTCOME_SKIPPED,ESP_ERR_INVALID_STATE,ESP_OK,empty);return ESP_OK;
    }
    eg_tool_argument_t args[EG_TOOL_ARG_LIMIT]={0};
    for(size_t i=0;i<r.argument_count;++i){
        args[i].type=r.arguments[i].type;
        if(args[i].type==EG_TOOL_VALUE_TEXT)args[i].value.text=r.text+r.arguments[i].value;
        else args[i].value.number=r.arguments[i].value;
    }
    /* Existing invocation checks availability, add-on policy, slot and
     * same-tool exclusion, typed schema and background-owner admission. */
    const eg_tool_request_t request={.id=r.tool_id,.background=true,.arguments=args,.argument_count=r.argument_count};
    err=eg_tools_invoke(m->tools,&request,now,&m->tool_token);
    if(!m->tool_token){
        settle(m,EG_AUTO_OUTCOME_SKIPPED,err?err:ESP_ERR_INVALID_STATE,ESP_OK,empty);return ESP_OK;
    }
    m->timeout_us=timeout;
    return reconcile(m,now); /* includes synchronous completion/start failure */
}
bool eg_automation_quiescent(const eg_automation_t *m)
{
    if(!m||!m->initialized||m->quarantined||m->active!=EG_AUTOMATION_NONE||eg_automation_next_due(m)!=EG_AUTOMATION_NO_DEADLINE)return false;
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)
        if(m->slots[i].state==EG_AUTO_ARMED||m->slots[i].state==EG_AUTO_PENDING)return false;
    return true;
}
