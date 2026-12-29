#include "eg_automation.h"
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
    return 0;
}
