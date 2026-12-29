#include "eg_automation_reference.h"
#include "eg_automation_dispatch.h"
#include "eg_reference_tools.h"
#include "eg_memory.h"
#include <assert.h>
#include <string.h>
static eg_automation_t m;
static eg_management_t mgmt;
static eg_tools_t tools;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_tool_slot_t bg;
static uint64_t now;
static unsigned admitted;
uint64_t eg_system_uptime_us(void){return now;}
void eg_memory_snapshot(eg_memory_info_t *out){*out=(eg_memory_info_t){0};}
static esp_err_t admit(void *ctx,uint8_t owner){(void)ctx;(void)owner;++admitted;return ESP_OK;}
static esp_err_t retire(void *ctx,uint8_t owner){(void)ctx;(void)owner;return ESP_OK;}
static const eg_tool_binding_t bind={.admit=admit,.retire=retire,.events=&events,.background=&bg,.foreground_owner=1,.background_owner=2};
static const eg_management_operation_t ops[]={
    {.id=EG_MGMT_OP_AUTO_READ,.name="auto-read",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_READ,.request_size=3,.response_max=64,.handle=eg_automation_manage_read,.context=&m},
    {.id=EG_MGMT_OP_AUTO_PUT,.name="auto-put",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,.request_size=64,.handle=eg_automation_manage_put,.context=&m},
    {.id=EG_MGMT_OP_AUTO_TEXT,.name="auto-text",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,.request_size=EG_AUTO_TEXT_BYTES,.handle=eg_automation_manage_text,.context=&m},
    {.id=EG_MGMT_OP_AUTO_COMMAND,.name="auto-command",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,.request_size=7,.handle=eg_automation_manage_command,.context=&m},
    {.id=EG_MGMT_OP_AUTO_REFERENCE,.name="auto-ref",.group=EG_MGMT_AUTOMATION,.access=EG_MGMT_WRITE,.request_size=3,.handle=eg_automation_reference_install,.context=&m},
};
static eg_management_code_t run(uint16_t op,const uint8_t *p,size_t n,eg_management_result_t *r)
{
    uint32_t token;
    eg_management_code_t code=eg_management_submit(&mgmt,EG_MGMT_LOCAL,op,p,n,&token);
    if(code)return code;
    code=eg_management_pump(&mgmt);assert(eg_management_query(&mgmt,token,r));return code;
}
static void command(const char *s)
{char line[64];strcpy(line,s);assert(eg_automation_console_line(line,&mgmt));}
int main(void)
{
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_AUTOMATION|EG_CAP_MANAGEMENT));
    size_t count;const eg_tool_descriptor_t *catalog=eg_reference_tools(&count);
    assert(eg_tools_init(&tools,catalog,count,&caps)&&eg_tools_bind(&tools,&bind)==ESP_OK);
    assert(eg_automation_init(&m,&tools,&caps,&events)==ESP_OK);
    assert(eg_management_init(&mgmt,ops,sizeof(ops)/sizeof(*ops),&caps,&events)==EG_MGMT_OK);
    const uint16_t group=EG_MGMT_GROUP(EG_MGMT_AUTOMATION);
    eg_management_policy_t policy=mgmt.policy;policy.read_groups|=group;
    assert(eg_management_set_policy(&mgmt,policy)==EG_MGMT_OK);
    uint8_t ref[]={1,0,0},q[]={EG_AUTO_READ_LIST,0,0};eg_management_result_t r;
    assert(run(EG_MGMT_OP_AUTO_READ,q,3,&r)==EG_MGMT_OK&&r.value.length==4);
    assert(run(EG_MGMT_OP_AUTO_REFERENCE,ref,3,&r)==EG_MGMT_DENIED);
    command("auto ref 1 0");assert(!m.count); /* unstarted */
    assert(eg_automation_start(&m,0)==ESP_OK);
    command("auto ref 1 0");assert(m.count==1&&!m.enabled&&!admitted);
    command("auto ref 1 1");assert(m.count==1); /* no overwrite */
    command("auto ref 2 1");command("auto ref 3 2");assert(m.count==3);
    assert(mgmt.policy.write_groups==0);
    eg_automation_rule_t rule;assert(eg_automation_read(&m,1,&rule)&&!rule.enabled&&rule.trigger==EG_AUTOMATION_MANUAL);
    assert(eg_automation_read(&m,2,&rule)&&!rule.enabled&&rule.initial_delay_s==3);
    assert(eg_automation_read(&m,3,&rule)&&!rule.enabled&&rule.interval_s==60);
    q[0]=EG_AUTO_READ_RULE;q[1]=1;
    assert(run(EG_MGMT_OP_AUTO_READ,q,3,&r)==EG_MGMT_OK&&r.value.length==64);
    uint8_t meta[64];memcpy(meta,r.value.bytes,64);meta[32]=50;
    policy.write_groups=group;assert(eg_management_set_policy(&mgmt,policy)==EG_MGMT_OK);
    assert(run(EG_MGMT_OP_AUTO_PUT,meta,64,&r)==EG_MGMT_OK);
    assert(eg_automation_read(&m,1,&rule)&&rule.arguments[0].value==50);
    meta[9]=1;assert(run(EG_MGMT_OP_AUTO_PUT,meta,64,&r)==EG_MGMT_HANDLER_ERROR);
    meta[9]=0;meta[2]=EG_REF_UPTIME;assert(run(EG_MGMT_OP_AUTO_PUT,meta,64,&r)==EG_MGMT_HANDLER_ERROR);
    meta[2]=EG_REF_WAIT;
    uint32_t token;assert(eg_management_submit(&mgmt,EG_MGMT_REMOTE,EG_MGMT_OP_AUTO_PUT,meta,64,&token)==EG_MGMT_DENIED&&!token);
    policy.write_groups=0;assert(eg_management_set_policy(&mgmt,policy)==EG_MGMT_OK);
    command("auto enable 1");command("auto on");command("auto run 1");
    assert(eg_automation_next_due(&m)==2000000);
    assert(eg_automation_dispatch_step(&m,0,0)==ESP_OK&&!admitted);
    assert(eg_automation_dispatch_step(&m,1999999,0)==ESP_OK&&!admitted);
    now=2000000;
    assert(!admitted);assert(eg_automation_dispatch_step(&m,now,0)==ESP_OK&&admitted==1);
    command("auto disable 1");assert(eg_automation_dispatch_step(&m,now,0)==ESP_OK&&!m.tool_token);
    q[0]=EG_AUTO_READ_STATUS;
    assert(run(EG_MGMT_OP_AUTO_READ,q,3,&r)==EG_MGMT_OK&&r.value.length==50&&r.value.bytes[32]==EG_AUTO_OUTCOME_CANCELLED);
    command("auto add 4 3 3 1 60 10");assert(eg_automation_read(&m,4,&rule)&&!rule.enabled&&rule.interval_s==60&&rule.arguments[0].value==10);
    command("auto add 5 3 3 1 60 4294967296");assert(m.count==4);
    command("auto remove 4");assert(m.count==3);
    command("auto off");assert(!m.enabled&&mgmt.policy.write_groups==0);
    /* Unreferenced text cannot leak through the local rule configuration. */
    policy.write_groups=group;assert(eg_management_set_policy(&mgmt,policy)==EG_MGMT_OK);
    uint8_t unused[EG_AUTO_TEXT_BYTES];memset(unused,0x41,sizeof(unused));unused[0]=1;unused[1]=0;
    assert(run(EG_MGMT_OP_AUTO_TEXT,unused,sizeof(unused),&r)==EG_MGMT_OK);
    assert(eg_automation_read(&m,1,&rule));
    for(size_t i=0;i<sizeof(rule.text);++i)assert(!rule.text[i]);
    assert(eg_management_shutdown(&mgmt)==EG_MGMT_OK&&eg_automation_shutdown(&m)==ESP_OK&&eg_tools_shutdown(&tools));
    return 0;
}
