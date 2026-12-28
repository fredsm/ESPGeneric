#include <assert.h>
#include "eg_tools.h"
#include "eg_tool_services.h"

typedef struct {
    eg_tools_t *m;
    eg_resources_t *resources;
    unsigned starts, steps, stops;
    uint8_t tag;
    eg_tool_exit_t reason;
    esp_err_t start_error, stop_error, step_error;
    bool immediate, complete, claim, leak;
} fake_t;
static const eg_resource_key_t pin={EG_RESOURCE_GPIO,2};

static esp_err_t start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *args,size_t count,eg_tool_next_t *next)
{
    (void)args; (void)count;
    fake_t *f=ctx;
    ++f->starts;f->tag=owner;
    assert(!eg_tools_quiescent(f->m));
    assert(eg_tools_pump(f->m,now)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_cancel(f->m,1)==ESP_ERR_INVALID_STATE);
    if (f->claim) assert(eg_resources_claim(f->resources,owner,&pin,1));
    if (f->immediate) next->due_us=now;
    next->complete=f->complete;
    return f->start_error;
}
static esp_err_t step(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    fake_t *f=ctx;
    assert(owner==f->tag && !eg_tools_quiescent(f->m));
    ++f->steps;
    next->complete=f->complete;
    if (f->immediate) next->due_us=now;
    return f->step_error;
}
static esp_err_t stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{
    fake_t *f=ctx;
    assert(owner==f->tag && !eg_tools_quiescent(f->m));
    ++f->stops;f->reason=reason;
    if (f->claim && !f->leak && !f->stop_error) assert(eg_resources_release(f->resources,owner,&pin,1));
    return f->stop_error;
}
static const eg_tool_ops_t ops={.start=start,.step=step,.stop=stop};

static bool allow_policy=true;
static bool enabled(void *context,uint16_t id)
{
    (void)context;
    return id!=1 || allow_policy;
}
static void edge_cases(void)
{
    eg_capabilities_t caps;
    eg_tools_t m={0};
    eg_resources_t resources;
    eg_resources_init(&resources,NULL);
    fake_t f={.m=&m,.resources=&resources,.immediate=true};
    const eg_tool_descriptor_t d={.name="edge",.id=1,.flags=EG_TOOL_BACKGROUND,.ops=&ops,.context=&f};
    eg_tool_services_t services={.resources=&resources};
    const eg_tool_binding_t binding={.admit=eg_tool_services_admit,.retire=eg_tool_services_retire,
        .context=&services,.foreground_owner=16,.background_owner=EG_RESOURCE_NO_OWNER};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS));
    assert(eg_tools_init(&m,&d,1,&caps));
    assert(!eg_tools_bind(&m,&binding));
    assert(eg_tools_start(&m,1,true,0)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_tools_start(&m,1,false,EG_TOOL_NO_DEADLINE)==ESP_ERR_INVALID_STATE);
    assert(!eg_tools_start(&m,1,false,0));
    f.step_error=ESP_FAIL;
    assert(eg_tools_pump(&m,EG_TOOL_MIN_STEP_US)==ESP_FAIL && f.stops==1);
    assert(eg_tools_quiescent(&m));
    f.step_error=0;
    assert(eg_tools_start(&m,1,false,UINT64_MAX-1)==ESP_ERR_INVALID_STATE && f.stops==2);
    assert(eg_tools_quiescent(&m));
    f.immediate=false;f.stop_error=ESP_FAIL;
    assert(!eg_tools_start(&m,1,false,UINT64_MAX-1));
    assert(eg_tools_cancel(&m,1)==ESP_FAIL && f.stops==3);
    assert(!eg_tools_shutdown(&m) && f.stops==3);
}
int main(void)
{
    edge_cases();
    eg_capabilities_t caps;
    eg_tools_t m={0};
    eg_tool_slot_t bg={0};
    eg_event_bus_t events;eg_events_init(&events);
    eg_resources_t resources;
    const eg_resource_policy_t policy={.gpio=UINT64_C(1)<<2};
    eg_resources_init(&resources,&policy);
    fake_t f={.m=&m,.resources=&resources,.claim=true,.immediate=true};
    fake_t b={.m=&m,.resources=&resources};
    fake_t r={.m=&m,.resources=&resources};
    const eg_tool_descriptor_t catalog[]={
        {.id=1,.name="foreground",.ops=&ops,.context=&f},
        {.id=2,.name="background",.flags=EG_TOOL_BACKGROUND,.ops=&ops,.context=&b},
        {.id=3,.name="storage",.required=EG_CAP_STORAGE,.ops=&ops,.context=&r},
        {.id=4,.name="metadata"},
    };
    eg_tool_services_t services={.resources=&resources};
    eg_tool_binding_t binding={.admit=eg_tool_services_admit,.retire=eg_tool_services_retire,
        .context=&services,.enabled=enabled,.events=&events,.background=&bg,.foreground_owner=16,.background_owner=17};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_STORAGE));
    assert(eg_tools_init(&m,catalog,4,&caps));
    assert(eg_tools_start(&m,1,false,0)==ESP_ERR_INVALID_STATE);
    binding.background_owner=16;assert(eg_tools_bind(&m,&binding)==ESP_ERR_INVALID_ARG);
    binding.background_owner=17;bg.token=1;assert(eg_tools_bind(&m,&binding)==ESP_ERR_INVALID_STATE);
    bg.token=0;bg.result.value=1;assert(eg_tools_bind(&m,&binding)==ESP_ERR_INVALID_STATE);
    bg.result.value=0;assert(eg_tools_bind(&m,&binding)==ESP_OK);
    assert(eg_tools_bind(&m,&binding)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_quiescent(&m));
    assert(eg_tools_start(&m,4,false,0)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_tools_start(&m,1,true,0)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_tools_start(&m,3,false,0)==ESP_ERR_INVALID_STATE);
    assert(eg_resources_claim(&resources,16,&pin,1));
    assert(eg_tools_start(&m,1,false,0)==ESP_ERR_INVALID_STATE && f.starts==0);
    assert(eg_resources_release(&resources,16,&pin,1));
    assert(!eg_tools_start(&m,1,false,10));
    assert(eg_resources_owner(&resources,pin)==16 && f.starts==1);
    assert(eg_tools_next_due(&m)==1010);
    assert(!eg_tools_start(&m,2,true,10) && b.tag==17);
    assert(eg_tools_start(&m,1,false,10)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_start(&m,2,false,10)==ESP_ERR_INVALID_STATE);
    assert(!eg_tools_pump(&m,1009) && !f.steps && !b.steps);
    assert(eg_tools_pump(&m,1008)==ESP_ERR_INVALID_STATE);
    assert(!eg_tools_wake(&m,2,1009));
    assert(eg_tools_next_due(&m)==1009);
    assert(!eg_tools_pump(&m,1010) && f.steps==1 && b.steps==1);
    assert(!eg_tools_pump(&m,1010) && f.steps==1 && b.steps==1);
    assert(eg_tools_next_due(&m)==2010);
    assert(!eg_tools_cancel(&m,1) && f.stops==1 && f.reason==EG_TOOL_EXIT_CANCEL);
    assert(eg_resources_owner(&resources,pin)==EG_RESOURCE_NO_OWNER);
    eg_tool_status_t status;
    assert(eg_tools_status(&m,false,&status) && status.state==EG_TOOL_CANCELLED && status.id==1);
    assert(!eg_tools_quiescent(&m));
    events.dispatching=true;
    assert(eg_tools_cancel(&m,2)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_pump(&m,2010)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    b.complete=true;assert(!eg_tools_wake(&m,2,1010));assert(!eg_tools_pump(&m,1010));
    assert(eg_tools_status(&m,true,&status) && status.state==EG_TOOL_COMPLETED && b.stops==1);
    assert(eg_tools_quiescent(&m));
    f.immediate=false;b.complete=false;
    assert(!eg_tools_start(&m,1,false,1010));
    assert(!eg_tools_start(&m,2,true,1010));
    assert(eg_tools_next_due(&m)==EG_TOOL_NO_DEADLINE);
    allow_policy=false;
    assert(eg_tools_next_due(&m)==0);
    assert(eg_tools_pump(&m,1010)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_status(&m,false,&status) && status.state==EG_TOOL_FAILED);
    assert(eg_tools_status(&m,true,&status) && status.state==EG_TOOL_RUNNING);
    assert(eg_tools_next_due(&m)==EG_TOOL_NO_DEADLINE);
    assert(!eg_tools_cancel(&m,2));
    allow_policy=true;
    f.immediate=true;

    f.start_error=ESP_FAIL;assert(eg_tools_start(&m,1,false,1010)==ESP_FAIL);
    assert(f.stops==3 && f.reason==EG_TOOL_EXIT_ERROR && !resources.count);
    assert(eg_tools_status(&m,false,&status) && status.state==EG_TOOL_FAILED && status.error==ESP_FAIL);
    f.start_error=0;
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,true));
    assert(!eg_tools_start(&m,3,false,1010));
    assert(eg_tools_next_due(&m)==EG_TOOL_NO_DEADLINE);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_STORAGE,false));
    assert(eg_tools_next_due(&m)==0);
    assert(eg_tools_pump(&m,1010)==ESP_ERR_INVALID_STATE && r.stops==1 && r.steps==0);
    f.complete=true;assert(!eg_tools_start(&m,1,false,1010) && f.stops==4 && !resources.count);
    f.complete=false;f.leak=true;
    assert(!eg_tools_start(&m,1,false,1010));
    assert(eg_tools_cancel(&m,1)==ESP_ERR_INVALID_STATE);
    assert(eg_tools_status(&m,false,&status) && status.state==EG_TOOL_CLEANUP_FAILED && status.cleanup_error);
    assert(eg_resources_owner(&resources,pin)==16 && !eg_tools_quiescent(&m));
    assert(eg_tools_start(&m,1,false,1010)==ESP_ERR_INVALID_STATE);
    b.complete=false;assert(!eg_tools_start(&m,2,true,1010));
    assert(!eg_tools_shutdown(&m) && b.stops==3 && f.stops==5);
    assert(!eg_tools_shutdown(&m) && f.stops==5 && b.stops==3);
    assert(eg_resources_owner(&resources,pin)==16 && !caps.ready);
    return 0;
}
