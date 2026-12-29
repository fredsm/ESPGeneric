#include "eg_automation_dispatch.h"

static bool started(const eg_automation_t *m)
{return m&&m->initialized&&m->started&&m->tools&&m->tools->initialized&&!m->tools->closing;}
esp_err_t eg_automation_dispatch_step(eg_automation_t *m,uint64_t now,uint64_t utc)
{
    if(!started(m)||m->tools->busy||(m->events&&m->events->dispatching))return ESP_ERR_INVALID_STATE;
    if(now==UINT64_MAX||now<m->last_now||now<m->tools->last_now)return ESP_ERR_INVALID_ARG;
    /* Timeouts and cancellation take precedence over a due tool callback. */
    esp_err_t e=m->quarantined?ESP_OK:eg_automation_service(m,now,utc);
    if(eg_tools_next_due(m->tools)<=now){
        esp_err_t t=eg_tools_pump(m->tools,now);
        if(!e)e=t;
    }
    /* Reconcile only an already owned run, never admit a second rule here. */
    if(m->tool_token){
        eg_tool_status_t s;
        if(!eg_tools_query(m->tools,m->tool_token,&s)||s.state!=EG_TOOL_RUNNING){
            esp_err_t t=eg_automation_service(m,now,utc);
            if(!e)e=t;
        }
    }
    return e;
}
uint64_t eg_automation_dispatch_due(const eg_automation_t *m)
{
    if(!started(m))return EG_AUTOMATION_NO_DEADLINE;
    if(m->events&&m->events->count)return 0;
    uint64_t a=eg_automation_next_due(m),t=eg_tools_next_due(m->tools);
    return a<t?a:t;
}
bool eg_automation_dispatch_sleep_ready(const eg_automation_t *m,uint64_t now)
{
    if(!(started(m)&&!m->quarantined&&m->active==EG_AUTOMATION_NONE&&
        !m->tool_token&&!m->event_latches&&now!=UINT64_MAX&&now>=m->last_now&&
        now>=m->tools->last_now&&
        (m->caps->ready&(EG_CAP_AUTOMATION|EG_CAP_TOOLS))==(EG_CAP_AUTOMATION|EG_CAP_TOOLS)&&
        (!m->events||(!m->events->count&&!m->events->dispatching))&&
        eg_tools_quiescent(m->tools)&&eg_automation_dispatch_due(m)>now))return false;
    /* Even a sequence-exhausted or otherwise nonrunnable pending slot is
     * not an idle state. Do not infer quiescence from the sentinel alone. */
    for(size_t i=0;i<EG_AUTOMATION_LIMIT;++i)
        if(m->slots[i].state==EG_AUTO_PENDING||
           (m->slots[i].state==EG_AUTO_ARMED&&m->slots[i].due_us<=now))return false;
    return true;
}
