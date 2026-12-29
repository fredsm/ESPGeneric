#include <assert.h>
#include <string.h>
#include "eg_management_tools.h"
#include "eg_management_storage.h"
#include "eg_management_auth.h"
#include "eg_reference_tools.h"
#include "eg_memory.h"

static eg_tools_t tools;
static eg_storage_t storage;
static eg_management_t management;
static eg_management_auth_t auth;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_tool_slot_t background;
static bool allowed=true;
static unsigned mounts,unmounts,admissions;
static esp_err_t retire_error,unmount_error;
static uint64_t now=123000000;
static uint8_t key[32],reply[73];
static size_t written;
uint64_t eg_system_uptime_us(void){return now;}
void eg_memory_snapshot(eg_memory_info_t *v){*v=(eg_memory_info_t){.internal.free=456};}
static esp_err_t admit(void *ctx,uint8_t owner){(void)ctx;(void)owner;++admissions;return ESP_OK;}
static esp_err_t retire(void *ctx,uint8_t owner){(void)ctx;(void)owner;return retire_error;}
static bool enabled(void *ctx,uint16_t id){(void)ctx;(void)id;return allowed;}
static const eg_tool_binding_t binding={.admit=admit,.retire=retire,.enabled=enabled,
    .background=&background,.foreground_owner=2,.background_owner=3,.events=&events};
static esp_err_t mount(void *ctx,bool writable){(void)ctx;(void)writable;++mounts;return ESP_OK;}
static esp_err_t unmount(void *ctx){(void)ctx;++unmounts;return unmount_error;}
static const eg_storage_ops_t provider={.mount=mount,.unmount=unmount};
static const eg_storage_provider_t volumes[]={{.id=5,.kind=EG_STORAGE_FLASH,.capabilities=EG_STORAGE_READ|EG_STORAGE_WRITE,.ops=&provider},
    {.id=9,.kind=EG_STORAGE_SDMMC,.capabilities=EG_STORAGE_READ|EG_STORAGE_REMOVABLE,.ops=&provider}};
/* Auth verification path is real; test-only digest/persistence doubles. */
int mbedtls_sha256(const unsigned char *in,size_t n,unsigned char *out,int mode)
{assert(n==32&&!mode);for(unsigned i=0;i<32;++i)out[i]=in[i]^0xa5;return 0;}
void mbedtls_platform_zeroize(void *p,size_t n){volatile uint8_t *b=p;while(n--)*b++=0;}
bool eg_auth_record_valid(const eg_auth_record_t *r){return r&&!(r->write_groups&~r->read_groups);}
void eg_auth_store_load(eg_auth_store_t *s){*s=(eg_auth_store_t){0};}
eg_config_save_result_t eg_auth_store_save(eg_auth_store_t *s,const eg_config_state_t *c,const eg_auth_record_t *r)
{(void)c;s->value=*r;s->status=EG_CONFIG_LOADED;return EG_SAVE_OK;}
bool eg_config_writable(const eg_config_state_t *s){return s!=NULL;}
static const eg_management_operation_t ops[]={
    {.id=10,.name="tool-catalog",.access=EG_MGMT_READ,.group=EG_MGMT_TOOLS,.required=EG_CAP_TOOLS,.response_max=7,.handle=eg_management_tool_catalog,.context=&tools},
    {.id=11,.name="tool-run",.access=EG_MGMT_WRITE,.group=EG_MGMT_TOOLS,.required=EG_CAP_TOOLS,.request_size=2,.response_max=20,.handle=eg_management_tool_run,.context=&tools},
    {.id=12,.name="storage-status",.access=EG_MGMT_READ,.group=EG_MGMT_STORAGE,.response_max=29,.handle=eg_management_storage_status,.context=&storage}};
static eg_management_code_t call(uint16_t id,uint16_t arg,const uint8_t *token,eg_auth_channel_t channel)
{
    uint8_t frame[]={1,(uint8_t)id,(uint8_t)(id>>8),id==11?2:0,(uint8_t)arg,(uint8_t)(arg>>8)};
    return eg_management_auth_execute(&auth,&management,channel,token,32,frame,4+frame[3],reply,sizeof(reply),&written);
}
static uint32_t get(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
int main(void)
{
    /* A descriptor reusing a reviewed ID with a different provider is denied. */
    eg_tools_t forged={0};eg_capabilities_t forged_caps={0};
    const eg_tool_descriptor_t forged_catalog[]={ {.id=EG_REF_UPTIME,.name="Not uptime",.category=EG_TOOL_SYSTEM,.ops=&eg_ref_wait_ops} };
    const eg_tool_binding_t forged_binding={.admit=admit,.retire=retire,.foreground_owner=2,.background_owner=EG_RESOURCE_NO_OWNER};
    assert(eg_capabilities_init(&forged_caps,0,0,EG_CAP_TOOLS));
    assert(eg_tools_init(&forged,forged_catalog,1,&forged_caps));assert(!eg_tools_bind(&forged,&forged_binding));
    eg_management_value_t output;const uint8_t id[]={1,0};
    assert(!eg_management_tool_catalog(&forged,NULL,0,&output)&&output.length==1&&!output.bytes[0]);
    assert(eg_management_tool_run(&forged,id,2,&output)==ESP_ERR_NOT_SUPPORTED&&!admissions);
    assert(eg_tools_shutdown(&forged));
    const uint16_t tg=EG_MGMT_GROUP(EG_MGMT_TOOLS),sg=EG_MGMT_GROUP(EG_MGMT_STORAGE);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_STORAGE|EG_CAP_MANAGEMENT));
    eg_events_init(&events);
    size_t count;const eg_tool_descriptor_t *catalog=eg_reference_tools(&count);
    assert(eg_tools_init(&tools,catalog,count,&caps));assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_storage_init(&storage,volumes,2,&caps,&events));
    assert(!eg_management_init(&management,ops,3,&caps,&events));
    eg_management_auth_init(&auth);memset(key,0x11,sizeof(key));
    eg_config_state_t core={0};
    assert(eg_management_auth_provision(&auth,&management,&core,key,32,tg|sg,0)==EG_SAVE_OK);
    eg_management_policy_t policy={.enabled=true,.read_groups=tg|sg};
    assert(!eg_management_set_policy(&management,policy));
    assert(call(10,0,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&written==16&&reply[9]==2);
    assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_DENIED&&!admissions);
    policy.write_groups=tg;assert(!eg_management_set_policy(&management,policy));
    assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_DENIED&&!admissions); /* remote grant missing */
    assert(eg_management_auth_provision(&auth,&management,&core,key,32,tg|sg,tg)==EG_SAVE_OK);
    uint8_t wrong[32]={1};
    assert(call(11,1,wrong,EG_AUTH_CHANNEL_TLS)==EG_MGMT_DENIED&&!written&&!admissions);
    assert(call(11,1,key,EG_AUTH_CHANNEL_UNVERIFIED)==EG_MGMT_DENIED&&!written&&!admissions);
    assert(call(11,3,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_HANDLER_ERROR&&!admissions); /* wait denied */
    allowed=false;assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_HANDLER_ERROR&&!admissions);allowed=true;
    assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&written==29&&reply[15]==EG_TOOL_COMPLETED&&get(reply+17)==123);
    assert(call(11,2,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&get(reply+17)==456&&admissions==2);
    eg_tool_argument_t arg={.type=EG_TOOL_VALUE_U32,.value.number=100};
    uint32_t token;
    assert(!eg_tools_invoke(&tools,&(eg_tool_request_t){.id=EG_REF_WAIT,.arguments=&arg,.argument_count=1},now,&token));
    assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_HANDLER_ERROR);
    eg_tool_status_t status;assert(eg_tools_query(&tools,token,&status)&&status.state==EG_TOOL_RUNNING);
    assert(!eg_tools_cancel_run(&tools,token));
    /* Storage diagnostics are visible without mount-ready capability. */
    assert(call(12,0,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&written==38&&reply[9]==2&&reply[13]==EG_VOLUME_UNMOUNTED&&!mounts&&!unmounts);
    assert(!eg_storage_mount(&storage,5,true)&&mounts==1);
    assert(call(12,0,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&reply[13]==EG_VOLUME_MOUNTED&&reply[14]==1&&mounts==1&&!unmounts);
    unmount_error=ESP_FAIL;assert(eg_storage_unmount(&storage,5)==ESP_FAIL);
    assert(call(12,0,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&reply[13]==EG_VOLUME_QUARANTINED&&get(reply+20)==UINT32_MAX&&unmounts==1);
    /* Native retire failure remains quarantined and is not retried. */
    retire_error=ESP_FAIL;
    assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_OK&&reply[15]==EG_TOOL_CLEANUP_FAILED&&get(reply+25)==UINT32_MAX);
    assert(call(11,2,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_HANDLER_ERROR);
    policy.write_groups=0;assert(!eg_management_set_policy(&management,policy));
    assert(call(11,1,key,EG_AUTH_CHANNEL_TLS)==EG_MGMT_DENIED);
    return 0;
}
