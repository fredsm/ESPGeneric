#include <assert.h>
#include <string.h>
#include "eg_management_auth.h"
#include "nvs_flash.h"
#include "mbedtls/sha256.h"
#include "mbedtls/platform_util.h"

/* Test doubles only: native CI links the pinned SDK SHA-256 provider.
 * The mock records invocation and gives distinct deterministic digests;
 * it is deliberately not a cryptographic implementation. */
static unsigned hashes,clears,writes,commits,mounts,unmounts,calls;
static bool hash_error,mounted,opened,writable,exists;
static esp_err_t init_error,open_error,get_error,set_error,commit_error,deinit_error;
static uint8_t stored[48],pending[EG_AUTH_WIRE_SIZE];
static size_t stored_size;
int mbedtls_sha256(const unsigned char *data,size_t n,unsigned char *out,int is224)
{
    assert(n==32&&is224==0);++hashes;
    if(hash_error)return -1;
    for(unsigned i=0;i<32;++i)out[i]=(uint8_t)(data[i]^0xa5);
    return 0;
}
void mbedtls_platform_zeroize(void *p,size_t n)
{
    volatile uint8_t *b=p;while(n--)*b++=0;++clears;
}
esp_err_t nvs_flash_init_partition(const char *part)
{
    assert(!mounted&&!opened&&!strcmp(part,"eg_config"));
    ++mounts;if(init_error)return init_error;mounted=true;return ESP_OK;
}
esp_err_t nvs_flash_deinit_partition(const char *part)
{
    assert(mounted&&!opened&&!strcmp(part,"eg_config"));
    ++unmounts;mounted=false;return deinit_error;
}
esp_err_t nvs_open_from_partition(const char *part,const char *ns,nvs_open_mode_t mode,nvs_handle_t *h)
{
    assert(mounted&&!opened&&!strcmp(part,"eg_config")&&!strcmp(ns,"management"));
    if(open_error)return open_error;
    if(mode==NVS_READONLY&&!exists)return ESP_ERR_NVS_NOT_FOUND;
    opened=true;writable=mode==NVS_READWRITE;*h=1;return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *dest,size_t *n)
{
    assert(h==1&&opened&&!writable&&!strcmp(key,"auth_v1"));
    if(get_error)return get_error;
    if(!exists)return ESP_ERR_NVS_NOT_FOUND;
    if(*n<stored_size)return ESP_ERR_NVS_INVALID_LENGTH;
    memcpy(dest,stored,stored_size);*n=stored_size;return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *source,size_t n)
{
    assert(h==1&&opened&&writable&&!strcmp(key,"auth_v1")&&n==sizeof(pending));
    ++writes;if(set_error)return set_error;memcpy(pending,source,n);return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h)
{
    assert(h==1&&opened&&writable);++commits;if(commit_error)return commit_error;
    memcpy(stored,pending,sizeof(pending));stored_size=sizeof(pending);exists=true;return ESP_OK;
}
void nvs_close(nvs_handle_t h){assert(h==1&&opened);opened=false;}

static esp_err_t read_value(void *ctx,const uint8_t *p,size_t length,eg_management_value_t *out)
{
    (void)ctx;(void)p;assert(!length);++calls;out->bytes[0]=0x42;out->length=1;return ESP_OK;
}
static esp_err_t write_value(void *ctx,const uint8_t *p,size_t length,eg_management_value_t *out)
{
    (void)ctx;assert(length==1);++calls;
    if(p[0]==0xff)return -9;
    out->bytes[0]=p[0];out->length=1;return ESP_OK;
}
static eg_management_t management;
static eg_management_auth_t auth;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_config_state_t config={.value={0,1,0},.status=EG_CONFIG_DEFAULTS};
static const eg_management_operation_t ops[]={
    {.id=1,.name="read",.group=EG_MGMT_SYSTEM,.access=EG_MGMT_READ,.response_max=1,.handle=read_value},
    {.id=2,.name="write",.group=EG_MGMT_CONFIG,.access=EG_MGMT_WRITE,.request_size=1,.response_max=1,.handle=write_value},
    {.id=3,.name="restricted",.group=EG_MGMT_STORAGE,.access=EG_MGMT_READ,.response_max=1,.handle=read_value},
    {.id=20,.name="ota-status",.group=EG_MGMT_OTA,.access=EG_MGMT_READ,.response_max=1,.handle=read_value}
};
static uint8_t token[32],rotated[32],wrong[32],reply[EG_MANAGEMENT_API_RESPONSE_MAX];
static size_t written;
static const uint8_t read_frame[]={1,1,0,0},write_frame[]={1,2,0,1,7};
static eg_management_code_t invoke(eg_auth_channel_t channel,const uint8_t *key,size_t n,
    const uint8_t *frame,size_t size,size_t cap)
{
    written=999;
    return eg_management_auth_execute(&auth,&management,channel,key,n,frame,size,reply,cap,&written);
}
static void check_reply(eg_management_code_t code,uint16_t op,unsigned n)
{
    assert(written==9+n&&reply[0]==1&&reply[1]==code&&reply[2]==(uint8_t)op&&reply[3]==(op>>8)&&reply[8]==n);
}
static void codec(void)
{
    uint8_t frame[69]={1,0x34,0x12,64},out[74];eg_management_api_request_t req;
    assert(eg_management_api_decode(frame,68,&req)&&req.operation==0x1234&&req.length==64&&req.data==frame+4);
    assert(!eg_management_api_decode(frame,69,&req)&&!req.operation&&!req.data);
    assert(!eg_management_api_decode(frame,67,&req));
    frame[0]=2;assert(!eg_management_api_decode(frame,68,&req));frame[0]=1;
    frame[1]=frame[2]=0;assert(!eg_management_api_decode(frame,68,&req));
    assert(!eg_management_api_decode(NULL,4,&req));
    /* Exhaust the byte-sized length field and physical wire lengths. */
    for(unsigned declared=0;declared<256;++declared){
        frame[0]=1;frame[1]=1;frame[2]=0;frame[3]=(uint8_t)declared;
        for(size_t size=0;size<=sizeof(frame);++size){
            bool valid=declared<=EG_MANAGEMENT_BYTES&&size==4+declared;
            assert(eg_management_api_decode(frame,size,&req)==valid);
            if(!valid)assert(!req.operation&&!req.data&&!req.length);
        }
    }
    size_t n=999;assert(eg_management_api_encode(0x1234,EG_MGMT_OK,0,frame,64,out,73,&n));
    assert(n==73&&out[1]==0&&out[2]==0x34&&out[3]==0x12&&!memcmp(out+9,frame,64));
    assert(!eg_management_api_encode(1,EG_MGMT_OK,0,frame,64,out,72,&n)&&!n);
    assert(!eg_management_api_encode(1,EG_MGMT_DENIED,0,frame,1,out,73,&n)&&!n);
    assert(!eg_management_api_encode(1,EG_MGMT_HANDLER_ERROR,0,NULL,0,out,73,&n));
    assert(eg_management_api_encode(1,EG_MGMT_HANDLER_ERROR,-9,NULL,0,out,73,&n)&&n==9&&out[4]==247&&out[7]==255);
}
int main(void)
{
    codec();eg_events_init(&events);assert(eg_capabilities_init(&caps,0,0,EG_CAP_MANAGEMENT));
    assert(eg_management_init(&management,ops,4,&caps,&events)==EG_MGMT_OK);
    const uint16_t system=EG_MGMT_GROUP(EG_MGMT_SYSTEM),cfg=EG_MGMT_GROUP(EG_MGMT_CONFIG);
    for(unsigned i=0;i<32;++i){token[i]=(uint8_t)(i+1);rotated[i]=(uint8_t)(i+71);wrong[i]=0;}
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,system,0)==EG_SAVE_BLOCKED);
    eg_management_auth_init(&auth);assert(auth.initialized&&auth.store.status==EG_CONFIG_DEFAULTS&&!writes);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written&&!calls);
    assert(eg_management_auth_provision(&auth,&management,&config,token,31,system,0)==EG_SAVE_INVALID);
    assert(eg_management_auth_provision(&auth,&management,&config,wrong,32,system,0)==EG_SAVE_INVALID);
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,0,0)==EG_SAVE_INVALID);
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,system,cfg)==EG_SAVE_INVALID);
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,EG_MGMT_GROUP(EG_MGMT_AUTOMATION),0)==EG_SAVE_INVALID&&!writes);
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,EG_MGMT_GROUP(EG_MGMT_OTA),0)==EG_SAVE_INVALID&&!writes);
    hash_error=true;
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,system,0)==EG_SAVE_INVALID&&!writes);
    hash_error=false;
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,system,0)==EG_SAVE_OK);
    assert(writes==1&&commits==1&&stored_size==40&&memcmp(stored+8,token,32)&&clears);
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,system,0)==EG_SAVE_UNCHANGED&&writes==1);
    assert(invoke(EG_AUTH_CHANNEL_UNVERIFIED,token,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written&&!calls);
    assert(invoke((eg_auth_channel_t)2,token,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,31,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written);
    wrong[0]=7;
    assert(invoke(EG_AUTH_CHANNEL_TLS,wrong,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written);
    hash_error=true;
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written);
    hash_error=false;
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,3,sizeof(reply))==EG_MGMT_INVALID);
    check_reply(EG_MGMT_INVALID,0,0);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,4,9)==EG_MGMT_INVALID&&!calls);
    check_reply(EG_MGMT_INVALID,1,0);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,4,sizeof(reply))==EG_MGMT_OK&&calls==1);
    check_reply(EG_MGMT_OK,1,1);assert(reply[9]==0x42);
    const uint8_t ota_frame[]={1,20,0,0};
    eg_management_policy_t original=management.policy,ota_local=original;
    ota_local.read_groups|=EG_MGMT_GROUP(EG_MGMT_OTA);
    assert(eg_management_set_policy(&management,ota_local)==EG_MGMT_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,ota_frame,sizeof(ota_frame),sizeof(reply))==EG_MGMT_DENIED&&calls==1);
    assert(eg_management_set_policy(&management,original)==EG_MGMT_OK);

    uint32_t id;
    assert(eg_management_submit(&management,EG_MGMT_REMOTE,1,NULL,0,&id)==EG_MGMT_DENIED&&!id);
    assert(eg_management_submit(&management,EG_MGMT_LOCAL,1,NULL,0,&id)==EG_MGMT_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,4,sizeof(reply))==EG_MGMT_BUSY&&calls==1);
    assert(eg_management_auth_revoke(&auth,&management,&config)==EG_SAVE_BLOCKED);
    assert(eg_management_cancel(&management,id)==EG_MGMT_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,write_frame,5,sizeof(reply))==EG_MGMT_DENIED&&calls==1);
    eg_management_policy_t local={.enabled=true,.read_groups=system|cfg,.write_groups=cfg};
    assert(eg_management_set_policy(&management,local)==EG_MGMT_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,write_frame,5,sizeof(reply))==EG_MGMT_DENIED&&calls==1);
    assert(eg_management_auth_provision(&auth,&management,&config,rotated,32,system|cfg,cfg)==EG_SAVE_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,write_frame,5,sizeof(reply))==EG_MGMT_DENIED&&!written);
    local.write_groups=0;assert(eg_management_set_policy(&management,local)==EG_MGMT_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,write_frame,5,sizeof(reply))==EG_MGMT_DENIED&&calls==1);
    local.write_groups=cfg;assert(eg_management_set_policy(&management,local)==EG_MGMT_OK);
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,write_frame,5,9)==EG_MGMT_INVALID&&calls==1);
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,write_frame,5,sizeof(reply))==EG_MGMT_OK&&calls==2);
    check_reply(EG_MGMT_OK,2,1);assert(reply[9]==7);
    const uint8_t error_frame[]={1,2,0,1,255};
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,error_frame,5,sizeof(reply))==EG_MGMT_HANDLER_ERROR&&calls==3);
    check_reply(EG_MGMT_HANDLER_ERROR,2,0);assert(reply[4]==247&&reply[7]==255);
    const uint8_t unknown[]={1,99,0,0};
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,unknown,4,sizeof(reply))==EG_MGMT_NOT_FOUND);
    check_reply(EG_MGMT_NOT_FOUND,99,0);
    local.read_groups|=EG_MGMT_GROUP(EG_MGMT_STORAGE);assert(eg_management_set_policy(&management,local)==EG_MGMT_OK);
    const uint8_t restricted[]={1,3,0,0};
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,restricted,4,sizeof(reply))==EG_MGMT_DENIED&&calls==3);
    events.dispatching=true;
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,read_frame,4,sizeof(reply))==EG_MGMT_BUSY);
    assert(eg_management_auth_revoke(&auth,&management,&config)==EG_SAVE_BLOCKED);
    events.dispatching=false;
    eg_management_auth_stop(&auth);assert(!auth.initialized&&!auth.store.value.read_groups);
    eg_management_auth_init(&auth);assert(auth.store.status==EG_CONFIG_LOADED);
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,read_frame,4,sizeof(reply))==EG_MGMT_OK);
    commit_error=-9;
    assert(eg_management_auth_revoke(&auth,&management,&config)==EG_SAVE_IO&&auth.store.status==EG_CONFIG_UNAVAILABLE);
    assert(invoke(EG_AUTH_CHANNEL_TLS,rotated,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED&&!written);
    assert(eg_management_auth_revoke(&auth,&management,&config)==EG_SAVE_BLOCKED&&!opened&&!mounted);
    commit_error=0;
    eg_management_auth_stop(&auth);eg_management_auth_init(&auth);
    assert(auth.store.status==EG_CONFIG_LOADED);
    assert(eg_management_auth_revoke(&auth,&management,&config)==EG_SAVE_OK);
    assert(!auth.store.value.read_groups&&invoke(EG_AUTH_CHANNEL_TLS,rotated,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED);
    eg_management_auth_stop(&auth);eg_management_auth_init(&auth);
    assert(auth.store.status==EG_CONFIG_LOADED&&!auth.store.value.read_groups);
    assert(eg_management_auth_revoke(&auth,&management,&config)==EG_SAVE_UNCHANGED);
    stored[2]=2;eg_management_auth_stop(&auth);eg_management_auth_init(&auth);
    assert(auth.store.status==EG_CONFIG_UNSUPPORTED&&!auth.store.value.read_groups);
    assert(eg_management_auth_provision(&auth,&management,&config,token,32,system,0)==EG_SAVE_BLOCKED);
    stored[2]=1;stored[4]=1; /* enabled group but zero verifier */
    eg_management_auth_stop(&auth);eg_management_auth_init(&auth);assert(auth.store.status==EG_CONFIG_INVALID);
    assert(invoke(EG_AUTH_CHANNEL_TLS,token,32,read_frame,4,sizeof(reply))==EG_MGMT_DENIED);
    stored[4]=0;deinit_error=-7;eg_management_auth_stop(&auth);eg_management_auth_init(&auth);
    assert(auth.store.status==EG_CONFIG_UNAVAILABLE&&!auth.store.value.read_groups);
    assert(!opened&&!mounted&&mounts==unmounts&&hashes>0);
    return 0;
}
