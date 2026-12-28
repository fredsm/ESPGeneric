#include <assert.h>
#include <string.h>
#include "eg_tool_console.h"

static uint64_t now;
static unsigned starts,steps,stops;
static bool fail_start,bad_result,fail_stop;
static uint64_t clock_us(void) { return now; }
static esp_err_t admit(void *ctx,uint8_t owner) { (void)ctx;(void)owner;return ESP_OK; }
static esp_err_t start(void *ctx,uint8_t owner,uint64_t t,const eg_tool_argument_t *a,size_t count,eg_tool_next_t *n)
{
    (void)ctx;(void)owner;
    ++starts;
    assert(count==2 && a[0].value.signed_number==INT32_MIN && !strcmp(a[1].value.text,"hello"));
    n->due_us=t+1500;
    n->result=(eg_tool_result_t){.value=42,.type=EG_TOOL_VALUE_U32};
    return fail_start ? ESP_FAIL : ESP_OK;
}
static esp_err_t step(void *ctx,uint8_t owner,uint64_t t,eg_tool_next_t *n)
{
    (void)ctx;(void)owner;(void)t;++steps;
    n->complete=true;
    n->result=(eg_tool_result_t){.value=7,.type=bad_result?EG_TOOL_VALUE_BOOL:EG_TOOL_VALUE_U32};
    return ESP_OK;
}
static esp_err_t stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{
    (void)ctx;(void)owner;(void)reason;++stops;
    return fail_stop ? ESP_FAIL : ESP_OK;
}
static const eg_tool_ops_t ops={.start=start,.step=step,.stop=stop,
    .argument_types={EG_TOOL_VALUE_I32,EG_TOOL_VALUE_TEXT}};
static bool line(eg_tool_console_t *c,const char *input)
{
    char buf[EG_CONSOLE_LINE_SIZE];
    assert(strlen(input)<sizeof(buf));
    strcpy(buf,input);
    return eg_tool_console_line(buf,c);
}
int main(void)
{
    eg_capabilities_t caps;
    eg_tools_t m={0};
    eg_tool_slot_t bg={0};
    eg_event_bus_t events;eg_events_init(&events);
    const eg_tool_descriptor_t catalog[]={
        {.id=1,.name="one",.ops=&ops},
        {.id=2,.name="two",.ops=&ops,.flags=EG_TOOL_BACKGROUND}
    };
    const eg_tool_binding_t binding={.admit=admit,.retire=admit,.events=&events,
        .foreground_owner=16,.background_owner=17,.background=&bg};
    eg_tool_console_t c={.tools=&m,.events=&events,.now=clock_us};
    assert(eg_tool_console_wait(&c)==UINT32_MAX);
    assert(line(&c,"tool start 1"));
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS));
    assert(eg_tools_init(&m,catalog,2,&caps));
    assert(!eg_tools_bind(&m,&binding));
    assert(!line(&c,"other command"));
    assert(line(&c,"tools"));
    assert(line(&c,"tool start 1 -2147483649 hello"));
    assert(line(&c,"tool start 1 -2147483648 hello extra"));
    assert(line(&c,"tool start 65536 -2147483648 hello"));
    assert(!starts);
    eg_tool_argument_t a[]={{.type=EG_TOOL_VALUE_I32,.value.signed_number=INT32_MIN},
                            {.type=EG_TOOL_VALUE_TEXT,.value.text="hello"}};
    eg_tool_request_t req={.arguments=a,.argument_count=2,.id=1};
    uint32_t token=99;
    eg_tool_status_t s;
    a[1].value.text="bad\ntext";
    assert(eg_tools_invoke(&m,&req,now,&token)==ESP_ERR_INVALID_ARG && !token);
    a[1].value.text="1234567890123456789012345678901234567890123456789";
    assert(eg_tools_invoke(&m,&req,now,&token)==ESP_ERR_INVALID_ARG && !token);
    a[1].value.text="hello";
    req.argument_count=1;
    assert(eg_tools_invoke(&m,&req,now,&token)==ESP_ERR_INVALID_ARG && !token);
    req.argument_count=2;
    assert(!eg_tools_invoke(&m,&req,now,&token) && token==1);
    assert(eg_tools_query(&m,token,&s) && s.result.value==42 && s.state==EG_TOOL_RUNNING);
    assert(eg_tool_console_wait(&c)==2);
    now=1500;
    assert(eg_tool_console_wait(&c)==UINT32_MAX && steps==1 && stops==1);
    assert(eg_tools_query(&m,token,&s) && s.result.value==7 && s.state==EG_TOOL_COMPLETED);
    assert(line(&c,"tool start 1 -2147483648 hello") && c.owned[0]==2);
    assert(!eg_tools_query(&m,token,&s));
    assert(eg_tools_cancel_run(&m,token)==ESP_ERR_NOT_FOUND);
    assert(eg_tools_wake_run(&m,token,now)==ESP_ERR_NOT_FOUND);
    assert(line(&c,"tool bg 2 -2147483648 hello") && c.owned[1]==3);
    assert(line(&c,"tool cancel 4294967296") && stops==1);
    assert(line(&c,"tool status 3"));
    assert(!eg_tool_console_close(&c) && stops==3);
    assert(eg_tools_query(&m,3,&s) && s.state==EG_TOOL_CANCELLED);
    fail_start=true;
    assert(eg_tools_invoke(&m,&req,now,&token)==ESP_FAIL && token==4);
    assert(eg_tools_query(&m,token,&s) && s.state==EG_TOOL_FAILED && !s.result.type);
    fail_start=false;bad_result=true;
    assert(!eg_tools_invoke(&m,&req,now,&token) && token==5);
    now+=1500;
    assert(eg_tools_pump(&m,now)==ESP_ERR_INVALID_ARG);
    assert(eg_tools_query(&m,token,&s) && s.state==EG_TOOL_FAILED && s.result.value==42);
    assert(eg_tools_shutdown(&m));
    assert(eg_tools_init(&m,catalog,2,&caps));assert(!eg_tools_bind(&m,&binding));
    assert(!eg_tools_invoke(&m,&req,now,&token) && token==6);
    assert(!eg_tool_console_close(&c) && !eg_tools_quiescent(&m)); /* not console-owned */
    assert(!eg_tools_cancel_run(&m,token));
    m.sequence=UINT32_MAX;
    assert(eg_tools_invoke(&m,&req,now,&token)==ESP_ERR_INVALID_STATE && !token);
    assert(eg_tools_shutdown(&m));
    return 0;
}
