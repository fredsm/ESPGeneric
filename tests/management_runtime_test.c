#include <assert.h>
#include <string.h>
#include "eg_management.h"
#include "eg_lifecycle.h"

static eg_management_t management;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static unsigned calls;
static uint8_t mode;
static uint32_t active_token;

static esp_err_t echo(void *ctx,const uint8_t *bytes,size_t n,eg_management_value_t *out)
{
    assert(ctx==&management&&n==1);
    eg_management_result_t running;
    assert(eg_management_query(&management,active_token,&running));
    assert(running.state==EG_MGMT_RUNNING&&!running.value.length&&!running.value.bytes[0]);
    ++calls;
    assert(!eg_management_quiescent(&management));
    uint32_t token=123;
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,bytes,n,&token)==EG_MGMT_BUSY&&!token);
    assert(eg_management_pump(&management)==EG_MGMT_BUSY);
    assert(eg_management_cancel(&management,active_token)==EG_MGMT_BUSY);
    assert(eg_management_shutdown(&management)==EG_MGMT_BUSY);
    assert(eg_management_set_policy(&management,(eg_management_policy_t){0})==EG_MGMT_BUSY);
    out->bytes[0]=bytes[0];out->bytes[1]=99;
    out->length=mode==1?2:1;
    return mode==2?ESP_FAIL:ESP_OK;
}
static const eg_management_operation_t ops[]={
    {.id=1,.name="capabilities",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,
     .response_max=16,.handle=eg_management_capabilities,.context=&caps},
    {.id=2,.name="echo",.group=EG_MGMT_CONFIG,.access=EG_MGMT_WRITE,.required=EG_CAP_TOOLS,
     .request_size=1,.response_max=1,.handle=echo,.context=&management}
};
static int32_t start(void)
{return eg_management_init(&management,ops,2,&caps,&events);}
static int32_t stop(void)
{return eg_management_shutdown(&management);}
static void during_dispatch(const eg_event_t *event,void *ctx)
{
    (void)event;(void)ctx;
    uint32_t token=9;
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&token)==EG_MGMT_BUSY&&!token);
    assert(eg_management_pump(&management)==EG_MGMT_BUSY);
    assert(eg_management_shutdown(&management)==EG_MGMT_BUSY);
}
static eg_management_result_t query(uint32_t token)
{
    eg_management_result_t r;
    assert(eg_management_query(&management,token,&r));
    return r;
}
static uint32_t le32(const uint8_t *bytes)
{
    uint32_t v=0;
    for(unsigned i=0;i<4;++i)v|=(uint32_t)bytes[i]<<(8*i);
    return v;
}
int main(void)
{
    eg_events_init(&events);
    assert(eg_capabilities_init(&caps,EG_CAP_GPIO,0,EG_CAP_MANAGEMENT|EG_CAP_TOOLS));
    eg_management_operation_t invalid[2]={ops[0],ops[0]};
    assert(eg_management_init(&management,invalid,2,&caps,&events)==EG_MGMT_INVALID);
    invalid[1]=ops[1];invalid[1].request_size=65;
    assert(eg_management_init(&management,invalid,2,&caps,&events)==EG_MGMT_INVALID);
    invalid[1]=ops[1];invalid[1].name=ops[0].name;
    assert(eg_management_init(&management,invalid,2,&caps,&events)==EG_MGMT_INVALID);
    invalid[1]=ops[1];invalid[1].group=EG_MGMT_GROUP_COUNT;
    assert(eg_management_init(&management,invalid,2,&caps,&events)==EG_MGMT_INVALID);
    invalid[1]=ops[1];invalid[1].required=UINT32_C(1)<<31;
    assert(eg_management_init(&management,invalid,2,&caps,&events)==EG_MGMT_INVALID);
    assert(eg_management_init(&management,ops,EG_MANAGEMENT_LIMIT+1,&caps,&events)==EG_MGMT_INVALID);
    eg_capabilities_t missing={0};
    assert(eg_management_init(&management,ops,2,&missing,&events)==EG_MGMT_NOT_READY);
    assert(!(caps.ready&EG_CAP_MANAGEMENT)&&!management.initialized);
    assert(eg_management_init(&management,ops,2,&caps,&events)==EG_MGMT_OK);
    assert(eg_management_count(&management)==2&&eg_management_at(&management,2)==NULL);
    assert(eg_management_find(&management,1)==&ops[0]&&eg_management_find(&management,3)==NULL);
    assert(eg_management_quiescent(&management));
    assert(eg_management_availability(&management,1,EG_MGMT_REMOTE)==EG_MGMT_DENIED);
    uint32_t token=99;
    assert(eg_management_submit(&management,EG_MGMT_REMOTE,1,NULL,0,&token)==EG_MGMT_DENIED&&!token);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,99,NULL,0,&token)==EG_MGMT_NOT_FOUND&&!token);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,1,&token)==EG_MGMT_INVALID&&!token);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,"x",1,&token)==EG_MGMT_INVALID&&!token);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,"x",EG_MANAGEMENT_BYTES+1,&token)==EG_MGMT_INVALID&&!token);
    assert(eg_management_submit(&management,(eg_management_source_t)99,1,NULL,0,&token)==EG_MGMT_DENIED&&!token);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,"x",1,&token)==EG_MGMT_DENIED&&!token);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&token)==EG_MGMT_OK&&token);
    uint32_t old=token;
    assert(query(token).state==EG_MGMT_PENDING&&!eg_management_quiescent(&management));
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&token)==EG_MGMT_BUSY&&!token);
    assert(eg_management_pump(&management)==EG_MGMT_OK);
    eg_management_result_t r=query(old);
    assert(r.state==EG_MGMT_COMPLETE&&r.code==EG_MGMT_OK&&r.value.length==16);
    assert(le32(r.value.bytes)==EG_CAP_GPIO&&le32(r.value.bytes+4)==0);
    assert(le32(r.value.bytes+8)==(EG_CAP_MANAGEMENT|EG_CAP_TOOLS));
    assert(le32(r.value.bytes+12)==EG_CAP_MANAGEMENT);
    assert(eg_management_quiescent(&management));
    eg_management_policy_t policy={.enabled=true,.read_groups=EG_MGMT_ALL_GROUPS,
      .write_groups=EG_MGMT_GROUP(EG_MGMT_CONFIG)};
    assert(eg_management_set_policy(&management,(eg_management_policy_t){.write_groups=1})==EG_MGMT_INVALID);
    assert(eg_management_set_policy(&management,policy)==EG_MGMT_OK);
    assert(eg_management_availability(&management,2,EG_MGMT_LOCAL)==EG_MGMT_UNAVAILABLE);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_TOOLS,true));
    uint8_t arg=42;
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,&arg,1,&active_token)==EG_MGMT_OK);
    arg=1;
    r=query(active_token);
    assert(r.state==EG_MGMT_PENDING&&!r.value.length&&!r.value.bytes[0]);
    assert(!eg_management_query(&management,old,&r)&&!r.token);
    assert(eg_management_pump(&management)==EG_MGMT_OK&&calls==1);
    r=query(active_token);
    assert(r.value.length==1&&r.value.bytes[0]==42&&r.value.bytes[1]==0);
    assert(eg_management_pump(&management)==EG_MGMT_OK&&calls==1);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,&arg,1,&active_token)==EG_MGMT_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_TOOLS,false));
    assert(eg_management_pump(&management)==EG_MGMT_UNAVAILABLE&&calls==1);
    assert(query(active_token).code==EG_MGMT_UNAVAILABLE);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&token)==EG_MGMT_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_MANAGEMENT,false));
    assert(!eg_management_quiescent(&management));
    assert(eg_management_pump(&management)==EG_MGMT_NOT_READY);
    assert(query(token).code==EG_MGMT_NOT_READY);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_MANAGEMENT,true));
    assert(eg_capabilities_set_ready(&caps,EG_CAP_TOOLS,true));
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,&arg,1,&active_token)==EG_MGMT_OK);
    policy.enabled=false;
    assert(eg_management_set_policy(&management,policy)==EG_MGMT_OK);
    assert(eg_management_pump(&management)==EG_MGMT_DENIED&&calls==1);
    assert(query(active_token).code==EG_MGMT_DENIED);
    policy.enabled=true;assert(eg_management_set_policy(&management,policy)==EG_MGMT_OK);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,&arg,1,&active_token)==EG_MGMT_OK);
    assert(eg_management_cancel(&management,active_token)==EG_MGMT_OK);
    assert(query(active_token).code==EG_MGMT_CANCELLED&&calls==1&&management.result.value.bytes[0]==0);
    assert(eg_management_cancel(&management,active_token)==EG_MGMT_NOT_FOUND);
    for(mode=1;mode<=2;++mode){
        assert(eg_management_submit(&management,EG_MGMT_LOCAL,2,&arg,1,&active_token)==EG_MGMT_OK);
        assert(eg_management_pump(&management)==EG_MGMT_HANDLER_ERROR);
        r=query(active_token);
        assert(r.handler_error==(mode==1?ESP_ERR_INVALID_SIZE:ESP_FAIL)&&!r.value.length&&!r.value.bytes[0]);
    }
    assert(calls==3);
    assert(eg_events_subscribe(&events,EG_EVENT_ANY,during_dispatch,NULL));
    assert(eg_events_post(&events,(eg_event_t){.type=EG_EVENT_MANAGER_STATE}));
    assert(eg_events_dispatch(&events,1)==1);
    assert(eg_events_unsubscribe(&events,EG_EVENT_ANY,during_dispatch,NULL));
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&old)==EG_MGMT_OK);
    assert(eg_management_shutdown(&management)==EG_MGMT_OK&&!(caps.ready&EG_CAP_MANAGEMENT));
    assert(!eg_management_query(&management,old,&r)&&management.result.value.bytes[0]==0);
    /* Safe boot never activates the optional management service. */
    const eg_manager_t managers[]={{.id=0,.name="core",.flags=EG_MANAGER_REQUIRED},
      {.id=1,.name="management",.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(0),.init=start,.stop=stop}};
    eg_lifecycle_t lc={0};
    assert(eg_lifecycle_init(&lc,managers,2,NULL));
    assert(eg_lifecycle_boot(&lc,true)==EG_BOOT_SAFE&&!management.initialized);
    assert(eg_lifecycle_shutdown(&lc));
    lc=(eg_lifecycle_t){0};
    assert(eg_lifecycle_init(&lc,managers,2,NULL));
    assert(eg_lifecycle_boot(&lc,false)==EG_BOOT_NORMAL&&management.initialized);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&token)==EG_MGMT_OK&&token>old);
    management.sequence=UINT32_MAX;
    assert(eg_management_cancel(&management,token)==EG_MGMT_OK);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&token)==EG_MGMT_EXHAUSTED&&!token);
    assert(eg_lifecycle_shutdown(&lc)&&!management.initialized);
    return 0;
}
