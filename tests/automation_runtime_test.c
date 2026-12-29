#include "eg_automation.h"
#include "eg_automation_dispatch.h"
#include <assert.h>
#include <string.h>

static unsigned calls;
static esp_err_t start(void *c,uint8_t o,uint64_t n,const eg_tool_argument_t *a,size_t count,eg_tool_next_t *next)
{(void)c;(void)o;(void)n;(void)a;(void)count;(void)next;++calls;return ESP_OK;}
static esp_err_t step(void *c,uint8_t o,uint64_t n,eg_tool_next_t *next)
{(void)c;(void)o;(void)n;(void)next;++calls;return ESP_OK;}
static esp_err_t stop(void *c,uint8_t o,eg_tool_exit_t r)
{(void)c;(void)o;(void)r;++calls;return ESP_OK;}
static esp_err_t lease(void *c,uint8_t o){(void)c;(void)o;++calls;return ESP_OK;}
static const eg_tool_ops_t simple={.start=start,.step=step,.stop=stop};
static const eg_tool_ops_t typed={.start=start,.step=step,.stop=stop,.argument_types={EG_TOOL_VALUE_BOOL,EG_TOOL_VALUE_TEXT}};
static const eg_tool_descriptor_t catalog[]={
    {.id=1,.name="simple",.ops=&simple,.flags=EG_TOOL_BACKGROUND},
    {.id=2,.name="typed",.ops=&typed},
    {.id=3,.name="metadata"}
};
static eg_automation_rule_t rule(uint16_t id)
{return (eg_automation_rule_t){.id=id,.tool_id=1,.name="test",.enabled=1};}
#define SEC UINT64_C(1000000)
#define MIN UINT64_C(60000000)
#define DAY UINT64_C(86400000000)
#define SUNDAY UINT64_C(946771200000000)

static void triggers(void)
{
    eg_automation_t m={0};eg_tools_t tools={0};eg_capabilities_t caps={0};
    eg_event_bus_t events={0};eg_tool_slot_t bg={0};
    const eg_tool_binding_t b={.admit=lease,.retire=lease,.events=&events,.background=&bg,.foreground_owner=1,.background_owner=2};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION));
    assert(eg_tools_init(&tools,catalog,3,&caps)&&eg_tools_bind(&tools,&b)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    eg_automation_rule_t r=rule(1),out;eg_automation_status_t s;uint32_t token;
    r.trigger=EG_AUTOMATION_BOOT;r.initial_delay_s=3;
    assert(eg_automation_put(&m,&r)==ESP_OK);
    r=rule(2);r.trigger=EG_AUTOMATION_DELAYED;
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.initial_delay_s=1;assert(eg_automation_put(&m,&r)==ESP_OK);
    r=rule(3);r.trigger=EG_AUTOMATION_INTERVAL;
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.interval_s=5;r.initial_delay_s=2;
    assert(eg_automation_put(&m,&r)==ESP_OK);
    r.interval_s=EG_AUTOMATION_MAX_DELAY_S+1;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r=rule(4);r.trigger=EG_AUTOMATION_BOOT;r.enabled=0;
    assert(eg_automation_put(&m,&r)==ESP_OK);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_pump(&m,SEC)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_start(&m,SEC)==ESP_OK);
    assert(eg_automation_start(&m,SEC)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_next_due(&m)==4*SEC);
    assert(eg_automation_arm(&m,1,SEC,SEC)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_pump(&m,4*SEC-1)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_pump(&m,4*SEC)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_OK&&out.id==2);
    assert(eg_automation_finish(&m,token,ESP_OK)==ESP_OK);
    assert(eg_automation_pump(&m,5*SEC)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_OK&&out.id==3);
    /* Long-running interval is not duplicated, or caught up after completion. */
    assert(eg_automation_pump(&m,100*SEC)==ESP_OK);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_status(&m,3,&s)&&s.state==EG_AUTO_CLAIMED);
    assert(eg_automation_finish(&m,s.token,ESP_FAIL)==ESP_OK);
    assert(eg_automation_pump(&m,101*SEC)==ESP_OK);
    assert(eg_automation_status(&m,3,&s)&&s.state==EG_AUTO_ARMED&&s.due_us==106*SEC);
    assert(eg_automation_claim(&m,&out,&token)==ESP_OK&&out.id==1);
    assert(eg_automation_finish(&m,token,ESP_OK)==ESP_OK);
    assert(eg_automation_set_rule_enabled(&m,4,true)==ESP_OK);
    assert(eg_automation_set_rule_enabled(&m,1,false)==ESP_OK&&eg_automation_set_rule_enabled(&m,1,true)==ESP_OK);
    assert(eg_automation_pump(&m,105*SEC)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_set_rule_enabled(&m,3,false)==ESP_OK);
    assert(eg_automation_set_rule_enabled(&m,3,true)==ESP_OK&&eg_automation_next_due(&m)==0);
    assert(eg_automation_pump(&m,105*SEC)==ESP_OK&&eg_automation_next_due(&m)==107*SEC);
    assert(eg_automation_set_enabled(&m,false)==ESP_OK);
    assert(eg_automation_pump(&m,108*SEC)==ESP_OK&&eg_automation_quiescent(&m));
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_pump(&m,108*SEC)==ESP_OK&&eg_automation_next_due(&m)==109*SEC);
    assert(eg_automation_shutdown(&m)==ESP_OK);

    /* Boot rules configured while global gate is OFF never replay. */
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    r=rule(1);r.trigger=EG_AUTOMATION_BOOT;
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_start(&m,0)==ESP_OK);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_pump(&m,10*SEC)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_shutdown(&m)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    r=rule(1);r.trigger=EG_AUTOMATION_CALENDAR;
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.weekdays=1;r.utc_minute=1440;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.utc_minute=0;r.weekdays=128;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.weekdays=1;assert(eg_automation_put(&m,&r)==ESP_OK);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK&&eg_automation_start(&m,0)==ESP_OK);
    assert(eg_automation_pump(&m,2*SEC)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_pump_time(&m,2*SEC,SUNDAY-SEC)==ESP_OK&&eg_automation_next_due(&m)==3*SEC);
    assert(eg_automation_pump_time(&m,3*SEC,SUNDAY)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_OK&&out.id==1);
    assert(eg_automation_finish(&m,token,ESP_OK)==ESP_OK&&eg_automation_next_due(&m)==0);
    assert(eg_automation_pump_time(&m,4*SEC,SUNDAY+SEC)==ESP_OK&&eg_automation_next_due(&m)==3*SEC+7*DAY);
    /* Backward correction and repeated same minute do not re-fire. */
    assert(eg_automation_pump_time(&m,5*SEC,SUNDAY-SEC)==ESP_OK);
    assert(eg_automation_pump_time(&m,6*SEC,SUNDAY)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    /* Jump to matching minute is not catch-up. */
    assert(eg_automation_pump_time(&m,7*SEC,SUNDAY+7*DAY)==ESP_OK&&eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_next_due(&m)==7*SEC+7*DAY);
    /* Continuous week crosses boundary; loss invalidates pending candidate. */
    assert(eg_automation_pump_time(&m,7*SEC+7*DAY,SUNDAY+14*DAY)==ESP_OK&&eg_automation_next_due(&m)==0);
    assert(eg_automation_pump(&m,7*SEC+7*DAY)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_pump_time(&m,8*SEC+7*DAY,SUNDAY+14*DAY+SEC)==ESP_OK);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_pump_time(&m,9*SEC+7*DAY,1)==ESP_ERR_INVALID_ARG&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_shutdown(&m)==ESP_OK);
    /* Missed minutes expire, including a pending occurrence blocked by
     * another owner; no backfill when wall time becomes available. */
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_start(&m,0)==ESP_OK);
    assert(eg_automation_pump_time(&m,2*SEC,SUNDAY-SEC)==ESP_OK);
    assert(eg_automation_pump_time(&m,3*SEC+MIN,SUNDAY+MIN)==ESP_OK);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_pump_time(&m,3*SEC+7*DAY,SUNDAY+7*DAY)==ESP_OK&&eg_automation_next_due(&m)==0);
    assert(eg_automation_pump_time(&m,3*SEC+7*DAY+MIN,SUNDAY+7*DAY+MIN)==ESP_OK);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_set_rule_enabled(&m,1,false)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_set_rule_enabled(&m,1,true)==ESP_OK&&eg_automation_next_due(&m)==0);
    assert(eg_automation_pump_time(&m,3*SEC+7*DAY+MIN,SUNDAY+7*DAY+MIN)==ESP_OK);
    assert(eg_automation_next_due(&m)==3*SEC+14*DAY);
    assert(eg_automation_pump_time(&m,4*SEC+7*DAY+MIN,EG_AUTOMATION_UTC_END_US-1)==ESP_OK);
    assert(eg_automation_next_due(&m)==UINT64_MAX&&eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_shutdown(&m)==ESP_OK);

    /* Near sentinel, no deadline wrap or immediate-pump loop. */
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    r=rule(1);r.trigger=EG_AUTOMATION_INTERVAL;r.interval_s=1;r.initial_delay_s=60;
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_start(&m,UINT64_MAX-SEC)==ESP_ERR_INVALID_ARG);
    assert(eg_automation_start(&m,UINT64_MAX-3*SEC)==ESP_OK);
    assert(eg_automation_pump(&m,UINT64_MAX-SEC)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_shutdown(&m)==ESP_OK&&eg_tools_shutdown(&tools));
    assert(!calls);
}

typedef struct {
    unsigned starts, steps, stops;
    uint8_t owner, reason;
    bool immediate, fail_start, fail_stop, wait, typed;
} bridge_tool_t;
typedef struct { unsigned admit[3], retire[3]; bool deny_bg, disabled; } bridge_leases_t;
static esp_err_t bridge_start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *args,size_t n,eg_tool_next_t *next)
{
    bridge_tool_t *t=ctx;++t->starts;t->owner=owner;
    if(t->typed){
        assert(n==2&&args[0].type==EG_TOOL_VALUE_BOOL&&args[0].value.number==1);
        assert(args[1].type==EG_TOOL_VALUE_TEXT&&!strcmp(args[1].value.text,"sample"));
    }else assert(n==0);
    if(t->fail_start)return ESP_FAIL;
    if(t->immediate){next->complete=true;next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_U32,.value=42};}
    else if(!t->wait)next->due_us=now+SEC;
    return ESP_OK;
}
static esp_err_t bridge_step(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    (void)now;bridge_tool_t *t=ctx;assert(owner==t->owner);++t->steps;
    next->complete=true;next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_I32,.value=(uint32_t)-7};return ESP_OK;
}
static esp_err_t bridge_stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{
    bridge_tool_t *t=ctx;assert(owner==t->owner);++t->stops;t->reason=(uint8_t)reason;
    return t->fail_stop?ESP_FAIL:ESP_OK;
}
static esp_err_t bridge_admit(void *ctx,uint8_t owner)
{
    bridge_leases_t *l=ctx;assert(owner==1||owner==2);++l->admit[owner];
    return owner==2&&l->deny_bg?ESP_ERR_INVALID_STATE:ESP_OK;
}
static esp_err_t bridge_retire(void *ctx,uint8_t owner)
{
    bridge_leases_t *l=ctx;assert(owner==1||owner==2);++l->retire[owner];return ESP_OK;
}
static bool bridge_enabled(void *ctx,uint16_t id)
{return id!=1||!((bridge_leases_t *)ctx)->disabled;}
static void dispatch(void)
{
    eg_automation_t m={0};eg_tools_t tools={0};eg_capabilities_t caps={0};
    eg_event_bus_t events={0};eg_tool_slot_t bg={0};
    bridge_tool_t a={0};bridge_leases_t leases={0};
    const eg_tool_ops_t ops={.start=bridge_start,.step=bridge_step,.stop=bridge_stop};
    const eg_tool_descriptor_t cat[]={{.id=1,.name="work",.ops=&ops,.context=&a,.flags=EG_TOOL_BACKGROUND}};
    const eg_tool_binding_t b={.admit=bridge_admit,.retire=bridge_retire,.context=&leases,
        .events=&events,.background=&bg,.foreground_owner=1,.background_owner=2};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION));
    assert(eg_tools_init(&tools,cat,1,&caps)&&eg_tools_bind(&tools,&b)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    eg_automation_rule_t r=rule(1);r.trigger=EG_AUTOMATION_BOOT;r.timeout_s=1;
    assert(eg_automation_put(&m,&r)==ESP_OK);
    r.id=2;r.timeout_s=2;assert(eg_automation_put(&m,&r)==ESP_OK);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_dispatch_step(&m,0,0)==ESP_ERR_INVALID_STATE);
    assert(!eg_automation_dispatch_sleep_ready(&m,0));
    assert(eg_automation_start(&m,0)==ESP_OK);
    (void)eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    assert(eg_automation_dispatch_due(&m)==2*SEC);
    assert(eg_automation_dispatch_sleep_ready(&m,SEC));
    assert(!eg_automation_dispatch_sleep_ready(&m,2*SEC));
    assert(eg_automation_dispatch_step(&m,2*SEC,0)==ESP_OK&&a.starts==1&&a.steps==0);
    assert(!eg_automation_dispatch_sleep_ready(&m,2*SEC));
    (void)eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    assert(eg_automation_dispatch_due(&m)==3*SEC);
    assert(eg_automation_dispatch_step(&m,3*SEC,0)==ESP_OK&&a.steps==0&&a.starts==1&&a.stops==1);
    eg_automation_status_t st;assert(eg_automation_status(&m,1,&st)&&st.last.outcome==EG_AUTO_OUTCOME_TIMEOUT);
    assert(eg_automation_dispatch_step(&m,3*SEC,0)==ESP_OK&&a.starts==2);
    assert(eg_automation_dispatch_step(&m,4*SEC,0)==ESP_OK&&a.steps==1&&a.stops==2);
    assert(eg_automation_status(&m,2,&st)&&st.last.outcome==EG_AUTO_OUTCOME_SUCCESS);
    (void)eg_events_dispatch(&events,EG_EVENT_CAPACITY);
    assert(eg_automation_dispatch_due(&m)==UINT64_MAX&&eg_automation_dispatch_sleep_ready(&m,4*SEC));
    events.dispatching=true;assert(!eg_automation_dispatch_sleep_ready(&m,4*SEC));
    assert(eg_automation_dispatch_step(&m,4*SEC,0)==ESP_ERR_INVALID_STATE);events.dispatching=false;
    assert(eg_automation_dispatch_step(&m,3*SEC,0)==ESP_ERR_INVALID_ARG);
    m.quarantined=true;assert(!eg_automation_dispatch_sleep_ready(&m,4*SEC));m.quarantined=false;
    assert(eg_automation_shutdown(&m)==ESP_OK&&eg_tools_shutdown(&tools));
}

static void bridge(void)
{
    eg_automation_t m={0};eg_tools_t tools={0};eg_capabilities_t caps={0};
    eg_event_bus_t events={0};eg_tool_slot_t bg={0};
    bridge_tool_t a={.typed=true},b={.wait=true},fg={.wait=true},no_bg={.immediate=true};
    bridge_leases_t leases={0};
    const eg_tool_ops_t ops={.start=bridge_start,.step=bridge_step,.stop=bridge_stop};
    const eg_tool_ops_t typed_ops={.start=bridge_start,.step=bridge_step,.stop=bridge_stop,.argument_types={EG_TOOL_VALUE_BOOL,EG_TOOL_VALUE_TEXT}};
    const eg_tool_descriptor_t cat[]={
        {.id=1,.name="typed",.ops=&typed_ops,.context=&a,.flags=EG_TOOL_BACKGROUND},
        {.id=2,.name="waiting",.ops=&ops,.context=&b,.flags=EG_TOOL_BACKGROUND},
        {.id=3,.name="foreground",.ops=&ops,.context=&fg},
        {.id=4,.name="no-background",.ops=&ops,.context=&no_bg}};
    const eg_tool_binding_t binding={.admit=bridge_admit,.retire=bridge_retire,.context=&leases,
        .events=&events,.background=&bg,.foreground_owner=1,.background_owner=2,.enabled=bridge_enabled};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION));
    assert(eg_tools_init(&tools,cat,4,&caps)&&eg_tools_bind(&tools,&binding)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    eg_automation_rule_t r=rule(1),wait=rule(2),no=rule(3);eg_automation_status_t s;
    uint32_t foreground,run,old,foreign;
    r.argument_count=2;r.arguments[0]=(eg_automation_argument_t){.type=EG_TOOL_VALUE_BOOL,.value=1};
    r.arguments[1]=(eg_automation_argument_t){.type=EG_TOOL_VALUE_TEXT,.value=0};strcpy(r.text,"sample");
    wait.tool_id=2;wait.timeout_s=2;no.tool_id=4;
    r.timeout_s=EG_AUTOMATION_MAX_TIMEOUT_S+1;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.timeout_s=0;
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_put(&m,&wait)==ESP_OK&&eg_automation_put(&m,&no)==ESP_OK);
    assert(eg_automation_service(&m,0,0)==ESP_OK&&a.starts==0);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=3},0,&foreground)==ESP_OK);
    assert(eg_automation_arm(&m,1,0,0)==ESP_OK&&eg_automation_service(&m,0,0)==ESP_OK);
    assert(eg_automation_status(&m,1,&s)&&s.state==EG_AUTO_CLAIMED&&s.tool_token&&s.timeout_us==30*SEC);
    run=s.token;old=s.tool_token;
    assert(a.starts==1&&a.owner==2&&fg.owner==1&&fg.stops==0&&fg.steps==0);
    assert(eg_automation_finish(&m,run,ESP_OK)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_cancel_run(&m,run+1)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_service(&m,SEC,0)==ESP_OK&&a.steps==0);
    assert(eg_tools_pump(&tools,SEC)==ESP_OK&&a.steps==1&&a.stops==1&&fg.stops==0);
    assert(eg_automation_next_due(&m)==0);
    assert(eg_automation_service(&m,SEC,0)==ESP_OK&&eg_automation_status(&m,1,&s));
    assert(s.last.outcome==EG_AUTO_OUTCOME_SUCCESS&&s.last.token==run&&s.last.result.type==EG_TOOL_VALUE_I32);
    assert(s.last.result.value==(uint32_t)-7&&!s.tool_token&&s.timeout_us==UINT64_MAX&&leases.retire[2]==1);
    assert(eg_automation_arm(&m,1,SEC,2*SEC)==ESP_OK&&eg_automation_status(&m,1,&s)&&s.last.token==run);

    /* Resource denial, foreground-only descriptor and policy denial: skip once. */
    leases.deny_bg=true;
    assert(eg_automation_service(&m,2*SEC,0)==ESP_OK&&eg_automation_status(&m,1,&s));
    assert(s.last.outcome==EG_AUTO_OUTCOME_SKIPPED&&a.starts==1&&leases.retire[2]==1);
    leases.deny_bg=false;
    assert(eg_automation_arm(&m,3,2*SEC,2*SEC)==ESP_OK&&eg_automation_service(&m,2*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,3,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SKIPPED&&s.last.error==ESP_ERR_NOT_SUPPORTED&&!no_bg.starts);
    leases.disabled=true;
    assert(eg_automation_arm(&m,1,2*SEC,2*SEC)==ESP_OK&&eg_automation_service(&m,2*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,1,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SKIPPED&&a.starts==1);
    leases.disabled=false;
    a.fail_start=true;
    assert(eg_automation_arm(&m,1,2*SEC,2*SEC)==ESP_OK&&eg_automation_service(&m,2*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,1,&s)&&s.last.outcome==EG_AUTO_OUTCOME_FAILED&&s.last.error==ESP_FAIL&&a.stops==2);
    a.fail_start=false;a.immediate=true;
    assert(eg_automation_arm(&m,1,2*SEC,2*SEC)==ESP_OK&&eg_automation_service(&m,2*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,1,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SUCCESS&&s.last.result.value==42);
    assert(eg_tools_cancel_run(&tools,old)==ESP_ERR_NOT_FOUND);

    /* Timeout with no native deadline, exact cancellation, unrelated foreground preserved. */
    assert(eg_automation_arm(&m,2,2*SEC,2*SEC)==ESP_OK&&eg_automation_service(&m,2*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,2,&s)&&s.tool_token&&s.timeout_us==4*SEC);
    run=s.token;assert(eg_automation_next_due(&m)==4*SEC);
    assert(eg_automation_service(&m,4*SEC-1,0)==ESP_OK&&b.stops==0);
    assert(eg_automation_service(&m,4*SEC,0)==ESP_OK&&b.stops==1&&b.reason==EG_TOOL_EXIT_CANCEL);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_TIMEOUT&&s.last.error==ESP_ERR_TIMEOUT);
    assert(eg_automation_cancel_run(&m,run)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,2,&s)&&s.token!=run);
    assert(eg_automation_cancel_run(&m,run)==ESP_ERR_NOT_FOUND&&eg_automation_cancel_run(&m,s.token)==ESP_OK);
    assert(eg_automation_next_due(&m)==0&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_CANCELLED&&b.stops==2);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_set_rule_enabled(&m,2,false)==ESP_OK&&eg_automation_set_rule_enabled(&m,2,true)==ESP_OK);
    assert(eg_automation_service(&m,4*SEC,0)==ESP_OK&&b.stops==3);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_set_enabled(&m,false)==ESP_OK&&eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_service(&m,4*SEC,0)==ESP_OK&&b.stops==4);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_AUTOMATION,false));
    assert(eg_automation_next_due(&m)==0&&eg_automation_service(&m,4*SEC,0)==ESP_ERR_INVALID_STATE&&b.stops==5);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_AUTOMATION,true));

    /* Never preempt a foreign background run, even for matching tool ID. */
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=2,.background=true},4*SEC,&foreign)==ESP_OK);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SKIPPED&&b.stops==5);
    assert(eg_tools_cancel_run(&tools,foreign)==ESP_OK&&b.stops==6);
    /* Foreground same descriptor is excluded by Tool Manager. */
    assert(eg_tools_cancel_run(&tools,foreground)==ESP_OK&&fg.stops==1);
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=2},4*SEC,&foreground)==ESP_OK);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SKIPPED&&b.owner==1);
    assert(eg_tools_cancel_run(&tools,foreground)==ESP_OK&&b.stops==7);

    /* Foreign reuse after external cancellation is detected, not cancelled. */
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    assert(eg_automation_status(&m,2,&s)&&eg_tools_cancel_run(&tools,s.tool_token)==ESP_OK);
    assert(eg_tools_invoke(&tools,&(eg_tool_request_t){.id=2,.background=true},4*SEC,&foreign)==ESP_OK);
    assert(eg_automation_service(&m,4*SEC,0)==ESP_OK&&eg_automation_status(&m,2,&s));
    assert(s.last.outcome==EG_AUTO_OUTCOME_LOST&&b.stops==8);
    assert(eg_tools_cancel_run(&tools,foreign)==ESP_OK&&b.stops==9);

    /* Shutdown cancels only an owned run; no callback in event dispatch. */
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    events.dispatching=true;assert(eg_automation_service(&m,4*SEC,0)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_shutdown(&m)==ESP_ERR_INVALID_STATE);events.dispatching=false;
    assert(eg_automation_shutdown(&m)==ESP_OK&&b.stops==10);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    assert(eg_automation_put(&m,&wait)==ESP_OK&&eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_arm(&m,2,4*SEC,4*SEC)==ESP_OK&&eg_automation_service(&m,4*SEC,0)==ESP_OK);
    b.fail_stop=true;unsigned retired=leases.retire[2];
    assert(eg_automation_service(&m,6*SEC,0)==ESP_OK&&b.stops==11&&leases.retire[2]==retired);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_CLEANUP_FAILED&&s.last.error==ESP_ERR_TIMEOUT);
    assert(s.last.cleanup_error==ESP_FAIL&&s.quarantined&&!(caps.ready&EG_CAP_AUTOMATION));
    assert(eg_automation_set_enabled(&m,true)==ESP_ERR_INVALID_STATE&&!eg_automation_quiescent(&m));
    assert(eg_automation_shutdown(&m)==ESP_ERR_INVALID_STATE&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_service(&m,7*SEC,0)==ESP_ERR_INVALID_STATE&&b.stops==11);
    assert(!eg_tools_shutdown(&tools)&&b.stops==11);
}

static unsigned observed;
static void other_event(const eg_event_t *e,void *ctx)
{(void)e;(void)ctx;++observed;}
static void send_event(eg_event_bus_t *bus,uint16_t type,uint8_t src,uint8_t detail,int32_t value)
{
    assert(eg_events_post(bus,(eg_event_t){type,src,detail,value}));
    assert(eg_events_dispatch(bus,EG_EVENT_CAPACITY)>0);
}
static void event_triggers(void)
{
    eg_automation_t m={0};eg_tools_t tools={0};eg_capabilities_t caps={0};
    eg_event_bus_t bus={0};eg_tool_slot_t bg={0};
    bridge_tool_t a={.immediate=true};bridge_leases_t leases={0};
    const eg_tool_ops_t ops={.start=bridge_start,.step=bridge_step,.stop=bridge_stop};
    const eg_tool_descriptor_t cat[]={{.id=1,.name="event action",.ops=&ops,.context=&a,.flags=EG_TOOL_BACKGROUND}};
    const eg_tool_binding_t binding={.admit=bridge_admit,.retire=bridge_retire,.context=&leases,
        .events=&bus,.background=&bg,.foreground_owner=1,.background_owner=2,.enabled=bridge_enabled};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION|EG_CAP_STORAGE));
    assert(eg_tools_init(&tools,cat,1,&caps)&&eg_tools_bind(&tools,&binding)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&bus)==ESP_OK);
    eg_automation_rule_t r=rule(1),out;eg_automation_status_t s;
    r.trigger=EG_AUTOMATION_EVENT;r.event_source=2;r.event_detail=3;r.event_op=EG_AUTO_EVENT_LT;
    r.event_value=-1;r.required_ready=EG_CAP_STORAGE;
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.event_type=EG_EVENT_STORAGE_VOLUME;r.required_ready=UINT32_C(0x80000000);
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.required_ready=EG_CAP_STORAGE;r.event_op=255;
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.event_op=EG_AUTO_EVENT_LT;
    for(unsigned j=0;j<EG_EVENT_SUBSCRIBERS;++j)
        assert(eg_events_subscribe(&bus,(uint16_t)(j+1),other_event,NULL));
    assert(eg_automation_put(&m,&r)==ESP_ERR_NO_MEM&&eg_automation_count(&m)==0);
    assert(eg_events_unsubscribe(&bus,1,other_event,NULL));
    assert(eg_automation_put(&m,&r)==ESP_OK&&m.event_count==1);
    r.id=2;r.event_type=EG_EVENT_CONNECTION_STATE;r.event_op=EG_AUTO_EVENT_ANY;r.event_value=0;
    r.event_source=EG_AUTOMATION_EVENT_ANY;r.event_detail=EG_AUTOMATION_EVENT_ANY;
    r.initial_delay_s=2;r.interval_s=3;
    assert(eg_automation_put(&m,&r)==ESP_OK&&m.event_count==2);
    assert(!eg_events_subscribe(&bus,1,other_event,NULL));
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,true));
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2);
    assert(eg_automation_next_due(&m)==UINT64_MAX&&a.starts==0); /* before start */
    assert(eg_events_post(&bus,(eg_event_t){EG_EVENT_STORAGE_VOLUME,2,3,-2}));
    assert(eg_automation_start(&m,0)==ESP_OK);
    assert(eg_events_dispatch(&bus,EG_EVENT_CAPACITY)==1);
    assert(eg_automation_next_due(&m)==UINT64_MAX); /* queued before boundary */
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,1,3,-2);
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,4,-2);
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-1);
    assert(eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,false));
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,INT32_MIN);
    assert(eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,true));
    for(unsigned j=0;j<EG_EVENT_CAPACITY;++j)
        assert(eg_events_post(&bus,(eg_event_t){EG_EVENT_STORAGE_VOLUME,2,3,INT32_MIN}));
    assert(!eg_events_post(&bus,(eg_event_t){EG_EVENT_STORAGE_VOLUME,2,3,-2})&&bus.dropped==1);
    assert(eg_events_dispatch(&bus,EG_EVENT_CAPACITY)==EG_EVENT_CAPACITY);
    assert(a.starts==0&&eg_automation_next_due(&m)==0&&!eg_automation_quiescent(&m));
    assert(eg_automation_service(&m,SEC,0)==ESP_OK&&a.starts==0&&eg_automation_next_due(&m)==2*SEC);
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2); /* armed coalesces */
    assert(eg_automation_service(&m,2*SEC,0)==ESP_OK&&a.starts==1);
    assert(eg_automation_status(&m,1,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SUCCESS&&s.due_us==UINT64_MAX);
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2);
    assert(eg_automation_service(&m,2*SEC,0)==ESP_OK&&a.starts==1&&eg_automation_next_due(&m)==UINT64_MAX);
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2);
    assert(eg_automation_service(&m,3*SEC,0)==ESP_OK&&a.starts==2);
    /* The event's delay and condition are checked again before admission. */
    send_event(&bus,EG_EVENT_CONNECTION_STATE,99,123,77);
    assert(eg_automation_service(&m,3*SEC,0)==ESP_OK&&eg_automation_next_due(&m)==5*SEC);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,false));
    assert(eg_automation_service(&m,5*SEC,0)==ESP_OK&&a.starts==2);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SKIPPED);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,true));
    send_event(&bus,EG_EVENT_CONNECTION_STATE,0,0,0);
    assert(eg_automation_service(&m,6*SEC,0)==ESP_OK&&eg_automation_next_due(&m)==UINT64_MAX);
    send_event(&bus,EG_EVENT_CONNECTION_STATE,0,0,0);
    assert(eg_automation_service(&m,8*SEC,0)==ESP_OK&&eg_automation_next_due(&m)==10*SEC);
    assert(eg_automation_set_rule_enabled(&m,2,false)==ESP_OK&&eg_automation_set_rule_enabled(&m,2,true)==ESP_OK);
    assert(eg_automation_service(&m,10*SEC,0)==ESP_OK&&a.starts==2);
    /* Pre-edit or pre-enable queued events and old latches are not replayed. */
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2);
    assert(eg_automation_set_enabled(&m,false)==ESP_OK&&eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_service(&m,10*SEC,0)==ESP_OK&&a.starts==2);
    assert(eg_automation_read(&m,1,&out));
    assert(eg_events_post(&bus,(eg_event_t){EG_EVENT_STORAGE_VOLUME,2,3,-2}));
    assert(eg_automation_put(&m,&out)==ESP_OK&&eg_events_dispatch(&bus,EG_EVENT_CAPACITY)==1);
    assert(eg_automation_service(&m,10*SEC,0)==ESP_OK&&a.starts==2);
    assert(eg_events_post(&bus,(eg_event_t){EG_EVENT_STORAGE_VOLUME,2,3,-2}));
    assert(eg_automation_set_rule_enabled(&m,1,false)==ESP_OK&&eg_automation_set_rule_enabled(&m,1,true)==ESP_OK);
    assert(eg_events_dispatch(&bus,EG_EVENT_CAPACITY)==1);
    assert(eg_automation_service(&m,10*SEC,0)==ESP_OK&&a.starts==2);
    /* Running own tool suppresses its own events, including queued feedback. */
    a.immediate=false;a.wait=true;
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2);
    assert(eg_automation_service(&m,10*SEC,0)==ESP_OK&&a.starts==3);
    assert(eg_automation_status(&m,1,&s)&&s.tool_token);
    send_event(&bus,EG_EVENT_STORAGE_VOLUME,2,3,-2);
    assert(eg_events_post(&bus,(eg_event_t){EG_EVENT_STORAGE_VOLUME,2,3,-2}));
    assert(eg_automation_cancel_run(&m,s.token)==ESP_OK&&eg_automation_service(&m,10*SEC,0)==ESP_OK);
    assert(eg_events_dispatch(&bus,EG_EVENT_CAPACITY)==1);
    assert(eg_automation_service(&m,12*SEC,0)==ESP_OK&&a.starts==3&&eg_automation_next_due(&m)==UINT64_MAX);
    /* Existing non-event rules may also gate admission with capability bits. */
    r=rule(2);r.required_ready=EG_CAP_STORAGE;assert(eg_automation_put(&m,&r)==ESP_OK&&m.event_count==1);
    assert(eg_automation_arm(&m,2,12*SEC,12*SEC)==ESP_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,false));
    assert(eg_automation_service(&m,12*SEC,0)==ESP_OK&&a.starts==3);
    assert(eg_automation_status(&m,2,&s)&&s.last.outcome==EG_AUTO_OUTCOME_SKIPPED);
    assert(eg_automation_remove(&m,1)==ESP_OK&&m.event_count==0);
    assert(eg_events_subscribe(&bus,1,other_event,NULL)&&eg_events_unsubscribe(&bus,1,other_event,NULL));
    r=rule(1);r.trigger=EG_AUTOMATION_EVENT;r.event_type=EG_EVENT_POWER_POLICY;
    assert(eg_automation_put(&m,&r)==ESP_OK&&m.event_count==1);
    assert(eg_automation_shutdown(&m)==ESP_OK);
    assert(eg_events_subscribe(&bus,1,other_event,NULL));
    assert(eg_tools_shutdown(&tools));
    /* Optional bus absence must not prevent monotonic/manual automation. */
    eg_tool_binding_t no_bus=binding;no_bus.events=NULL;
    assert(eg_tools_init(&tools,cat,1,&caps)&&eg_tools_bind(&tools,&no_bus)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,NULL)==ESP_OK);
    assert(eg_automation_put(&m,&r)==ESP_ERR_NOT_SUPPORTED&&!eg_automation_count(&m));
    r=rule(1);assert(eg_automation_put(&m,&r)==ESP_OK);
    assert(eg_automation_shutdown(&m)==ESP_OK&&eg_tools_shutdown(&tools));
}

int main(void)
{
    eg_automation_t m={0};eg_tools_t tools={0};eg_capabilities_t caps={0};
    eg_event_bus_t events={0};eg_tool_slot_t bg={0};
    const eg_tool_binding_t b={.admit=lease,.retire=lease,.events=&events,.background=&bg,.foreground_owner=1,.background_owner=2};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION));
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_init(&tools,catalog,3,&caps));
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_bind(&tools,&b)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert((caps.ready&EG_CAP_AUTOMATION)&&!m.enabled&&eg_automation_count(&m)==0);
    assert(eg_automation_quiescent(&m)&&eg_automation_next_due(&m)==UINT64_MAX);

    eg_automation_rule_t r=rule(1),out;eg_automation_status_t s;uint32_t token,first;
    r.id=0;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r=rule(1);r.tool_id=3;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.tool_id=17;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r=rule(1);memset(r.name,'x',sizeof(r.name));assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r=rule(1);r.name[0]=1;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r=rule(1);r.trigger=UINT8_MAX;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r=rule(1);r.tool_id=2;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.argument_count=2;r.arguments[0]=(eg_automation_argument_t){.type=EG_TOOL_VALUE_BOOL,.value=2};
    r.arguments[1]=(eg_automation_argument_t){.type=EG_TOOL_VALUE_TEXT,.value=0};
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.arguments[0].value=1;r.arguments[1].value=UINT32_MAX;assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.arguments[1].value=0;memset(r.text,'x',sizeof(r.text));assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    r.text[48]=0;assert(eg_automation_put(&m,&r)==ESP_OK);
    r.text[0]='z';assert(eg_automation_read(&m,1,&out)&&out.text[0]=='x');
    /* An offset text argument retains exactly its validated string; padding
     * and unrelated bytes are discarded without changing the offset. */
    r.arguments[1].value=8;memset(r.text,'z',sizeof(r.text));
    memcpy(r.text+8,"abc",4);
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_read(&m,1,&out));
    assert(out.arguments[1].value==8&&!strcmp(out.text+8,"abc"));
    for(size_t i=0;i<sizeof(out.text);++i)if(i<8||i>=12)assert(!out.text[i]);
    memset(r.text+8,'x',sizeof(r.text)-8);
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_ARG);
    assert(eg_automation_read(&m,1,&out)&&!strcmp(out.text+8,"abc"));
    for(uint16_t i=2;i<=8;++i){r=rule(i);assert(eg_automation_put(&m,&r)==ESP_OK);}
    r=rule(9);assert(eg_automation_put(&m,&r)==ESP_ERR_NO_MEM);
    assert(eg_automation_count(&m)==8&&eg_automation_at(&m,7,&out)&&out.id==8);
    assert(!eg_automation_at(&m,8,&out)&&!out.id);
    assert(eg_automation_remove(&m,4)==ESP_OK&&eg_automation_at(&m,3,&out)&&out.id==5);
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_count(&m)==8);
    r=rule(1);assert(eg_automation_put(&m,&r)==ESP_OK);
    assert(eg_automation_arm(&m,1,0,10)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK);
    assert(eg_automation_set_rule_enabled(&m,1,false)==ESP_OK);
    assert(eg_automation_arm(&m,1,0,10)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_set_rule_enabled(&m,1,true)==ESP_OK);
    assert(eg_automation_arm(&m,1,10,9)==ESP_ERR_INVALID_ARG);
    assert(eg_automation_arm(&m,1,0,UINT64_MAX)==ESP_ERR_INVALID_ARG);
    assert(eg_automation_arm(&m,1,0,10)==ESP_OK);
    assert(eg_automation_arm(&m,1,1,20)==ESP_OK&&eg_automation_next_due(&m)==10);
    assert(eg_automation_arm(&m,2,1,10)==ESP_OK);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_NOT_FOUND&&token==0);
    assert(eg_automation_pump(&m,9)==ESP_OK&&eg_automation_next_due(&m)==10);
    assert(eg_automation_pump(&m,8)==ESP_ERR_INVALID_ARG);
    assert(eg_automation_pump(&m,10)==ESP_OK&&eg_automation_next_due(&m)==0);
    assert(eg_automation_claim(&m,&out,&first)==ESP_OK&&first&&out.id==1);
    assert(!eg_automation_quiescent(&m)&&eg_automation_next_due(&m)==UINT64_MAX);
    assert(eg_automation_claim(&m,&out,&token)==ESP_ERR_INVALID_STATE&&token==0);
    assert(eg_automation_remove(&m,1)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_put(&m,&r)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_shutdown(&m)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_finish(&m,first+1,ESP_OK)==ESP_ERR_NOT_FOUND);
    assert(eg_automation_finish(&m,first,ESP_FAIL)==ESP_OK);
    assert(eg_automation_status(&m,1,&s)&&s.state==EG_AUTO_FAILED&&s.error==ESP_FAIL);
    assert(eg_automation_claim(&m,&out,&token)==ESP_OK&&token!=first&&out.id==2);
    assert(eg_automation_arm(&m,3,10,20)==ESP_OK);
    assert(eg_automation_set_enabled(&m,false)==ESP_OK);
    assert(eg_automation_status(&m,3,&s)&&s.state==EG_AUTO_IDLE);
    assert(eg_automation_status(&m,2,&s)&&s.state==EG_AUTO_CLAIMED);
    assert(eg_automation_finish(&m,token,ESP_OK)==ESP_OK);
    assert(eg_automation_set_enabled(&m,true)==ESP_OK&&eg_automation_quiescent(&m));
    events.dispatching=true;assert(eg_automation_arm(&m,1,10,10)==ESP_ERR_INVALID_STATE);
    assert(eg_automation_shutdown(&m)==ESP_ERR_INVALID_STATE);events.dispatching=false;
    tools.busy=true;assert(eg_automation_set_enabled(&m,false)==ESP_ERR_INVALID_STATE);tools.busy=false;
    assert(eg_automation_arm(&m,1,10,10)==ESP_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_TOOLS,false));
    assert(eg_automation_pump(&m,10)==ESP_ERR_INVALID_STATE&&eg_automation_quiescent(&m));
    assert(eg_capabilities_set_ready(&caps,EG_CAP_TOOLS,true));
    assert(eg_automation_shutdown(&m)==ESP_OK&&!(caps.ready&EG_CAP_AUTOMATION));
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK&&m.sequence==token&&!m.enabled);
    assert(eg_automation_put(&m,&r)==ESP_OK&&eg_automation_set_enabled(&m,true)==ESP_OK);
    m.sequence=UINT32_MAX-1;
    assert(eg_automation_arm(&m,1,0,0)==ESP_OK&&eg_automation_pump(&m,0)==ESP_OK);
    assert(eg_automation_claim(&m,&out,&token)==ESP_OK&&token==UINT32_MAX);
    assert(eg_automation_finish(&m,token,ESP_OK)==ESP_OK);
    assert(eg_automation_arm(&m,1,0,0)==ESP_ERR_INVALID_STATE&&eg_automation_quiescent(&m));
    assert(eg_automation_shutdown(&m)==ESP_OK&&eg_tools_shutdown(&tools));
    assert(calls==0&&bg.state==EG_TOOL_IDLE&&tools.foreground.state==EG_TOOL_IDLE);
    triggers();
    bridge();
    event_triggers();
    dispatch();
    return 0;
}
