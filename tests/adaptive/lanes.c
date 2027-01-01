#define main legacy_automation_main
#include "../automation_runtime_test.c"
#undef main
#include "eg_pressure.h"
extern bool test_pressure;
static bool refuse;
static esp_err_t gate(void *ctx,uint8_t owner)
{
    return refuse?ESP_FAIL:lease(ctx,owner);
}

int main(void)
{
    eg_automation_t m={0};
    eg_tools_t tools={0};
    eg_capabilities_t caps={0};
    eg_event_bus_t events={0};
    eg_tool_slot_t bg={0};
    const eg_tool_binding_t binding={.admit=gate,.retire=gate,.events=&events,
        .background=&bg,.foreground_owner=1,.background_owner=2};
    const eg_tool_descriptor_t pair[]={
        {.id=3,.name="automatic",.ops=&simple,.flags=EG_TOOL_BACKGROUND},
        {.id=2,.name="manual",.ops=&simple}
    };
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION));
    assert(eg_tools_init(&tools,pair,2,&caps)&&!eg_tools_bind(&tools,&binding));
    assert(!eg_automation_init(&m,&tools,&caps,&events));
    eg_automation_rule_t r=rule(1);
    r.tool_id=3;
    assert(!eg_automation_put(&m,&r));
    assert(!eg_automation_set_enabled(&m,true));
    assert(!eg_automation_start(&m,0));
    test_pressure=true;
    assert(!eg_automation_arm(&m,1,3*SEC,3*SEC));
    assert(!eg_automation_dispatch_step(&m,3*SEC,0));
    eg_automation_status_t status;
    assert(eg_automation_status(&m,1,&status)&&status.last.error==ESP_ERR_NO_MEM);
    assert(!m.tool_token&&!calls&&!tools.lanes.committed);
    uint32_t w[EG_PRESSURE_WORDS];
    assert(eg_work_page(2,w)&&w[9]==EG_REFUSE_MEMBER&&!w[5]);
    refuse=true;
    assert(eg_tools_start(&tools,2,false,3*SEC)==ESP_FAIL);
    assert(!tools.lanes.committed&&!tools.lanes.observed&&!tools.sequence);
    refuse=false;
    assert(!eg_tools_start(&tools,2,false,3*SEC));
    extern void test_recover(void);
    test_recover();
    assert(!eg_automation_arm(&m,1,4*SEC,4*SEC));
    assert(!eg_automation_dispatch_step(&m,4*SEC,0)&&m.tool_token);
    assert(tools.lanes.committed==2 && tools.lanes.observed==2);
    assert(eg_work_page(2,w)&&w[5]==2&&w[6]==2&&w[7]==6);
    assert(tools.lane[1].token.subject.operation==m.tool_token);
    assert(!eg_automation_cancel_run(&m,m.sequence));
    assert(!eg_automation_dispatch_step(&m,4*SEC,0)&&!m.tool_token);
    assert(!eg_tools_cancel(&tools,2));
    assert(eg_tools_quiescent(&tools)&&!tools.lanes.committed&&!tools.lanes.observed);
    assert(!eg_automation_shutdown(&m));
    assert(!eg_tools_start(&tools,2,false,5*SEC));
    refuse=true;
    assert(eg_tools_cancel(&tools,2)==ESP_FAIL);
    assert(tools.lane[0].state==EG_GRANT_UNCERTAIN&&tools.lanes.committed==1);
    assert(!eg_tools_quiescent(&tools)&&!eg_tools_shutdown(&tools));
    assert(eg_work_page(2,w)&&w[5]==1&&w[6]==2&&w[7]==2&&w[9]==EG_REFUSE_CLEANUP);
    return 0;
}
