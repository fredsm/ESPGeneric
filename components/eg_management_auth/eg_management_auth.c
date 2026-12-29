#include "eg_management_auth.h"
#include "mbedtls/sha256.h"
#include "mbedtls/platform_util.h"

_Static_assert(EG_AUTH_GROUP_MASK==(EG_MGMT_GROUP(EG_MGMT_AUTOMATION)-1u),"auth wire group mask");
_Static_assert(sizeof(eg_management_auth_t)<=52,"auth resident budget");

static bool equal_digest(const uint8_t *a,const uint8_t *b)
{
    /* Do not turn verifier comparison into an early-exit memcmp. */
    volatile uint8_t diff=0;
    for(unsigned i=0;i<EG_AUTH_DIGEST_BYTES;++i)diff|=(uint8_t)(a[i]^b[i]);
    return diff==0;
}

static bool digest(const uint8_t *token,size_t length,uint8_t *out)
{
    if(!token||length!=EG_AUTH_TOKEN_BYTES)return false;
    uint8_t any=0;
    for(unsigned i=0;i<EG_AUTH_TOKEN_BYTES;++i)any|=token[i];
    return any&&mbedtls_sha256(token,length,out,0)==0;
}

void eg_management_auth_init(eg_management_auth_t *a)
{
    if(!a||a->initialized)return;
    eg_auth_store_load(&a->store);a->initialized=true;
}
void eg_management_auth_stop(eg_management_auth_t *a)
{
    if(a)mbedtls_platform_zeroize(a,sizeof(*a));
}

static bool can_provision(const eg_management_auth_t *a,const eg_management_t *m,
    const eg_config_state_t *core)
{
    return a&&a->initialized&&core&&eg_config_writable(core)&&eg_management_quiescent(m)&&
        !(m->events&&m->events->dispatching);
}

eg_config_save_result_t eg_management_auth_provision(eg_management_auth_t *a,eg_management_t *m,
    const eg_config_state_t *core,const uint8_t *token,size_t length,uint16_t reads,uint16_t writes)
{
    if(!can_provision(a,m,core))return EG_SAVE_BLOCKED;
    if(!reads||(reads&~EG_AUTH_GROUP_MASK)||(writes&~reads))return EG_SAVE_INVALID;
    eg_auth_record_t record={.read_groups=reads,.write_groups=writes};
    eg_config_save_result_t result=EG_SAVE_INVALID;
    if(digest(token,length,record.digest))result=eg_auth_store_save(&a->store,core,&record);
    mbedtls_platform_zeroize(&record,sizeof(record));
    return result;
}
eg_config_save_result_t eg_management_auth_revoke(eg_management_auth_t *a,eg_management_t *m,
    const eg_config_state_t *core)
{
    if(!can_provision(a,m,core))return EG_SAVE_BLOCKED;
    const eg_auth_record_t revoked={0};
    return eg_auth_store_save(&a->store,core,&revoked);
}

static bool authenticated(const eg_management_auth_t *a,eg_auth_channel_t channel,
    const uint8_t *token,size_t length)
{
    if(channel!=EG_AUTH_CHANNEL_TLS||!a||!a->initialized||a->store.status!=EG_CONFIG_LOADED||
       !a->store.value.read_groups||!eg_auth_record_valid(&a->store.value))return false;
    uint8_t hash[EG_AUTH_DIGEST_BYTES]={0};
    const bool ok=digest(token,length,hash)&&equal_digest(hash,a->store.value.digest);
    mbedtls_platform_zeroize(hash,sizeof(hash));
    return ok;
}
static eg_management_code_t reply_error(uint16_t op,eg_management_code_t code,uint8_t *reply,
    size_t capacity,size_t *written)
{
    (void)eg_management_api_encode(op,code,ESP_OK,NULL,0,reply,capacity,written);
    return code;
}

eg_management_code_t eg_management_auth_execute(eg_management_auth_t *a,eg_management_t *m,
    eg_auth_channel_t channel,const uint8_t *token,size_t token_length,const uint8_t *wire,
    size_t length,uint8_t *reply,size_t capacity,size_t *written)
{
    if(!written)return EG_MGMT_INVALID;
    *written=0;
    if(!authenticated(a,channel,token,token_length))return EG_MGMT_DENIED;
    if(!reply||capacity<EG_MANAGEMENT_API_RESPONSE_HEADER)return EG_MGMT_INVALID;
    eg_management_api_request_t req;
    if(!eg_management_api_decode(wire,length,&req))
        return reply_error(0,EG_MGMT_INVALID,reply,capacity,written);
    if(!m||!m->initialized)return reply_error(req.operation,EG_MGMT_NOT_READY,reply,capacity,written);
    if(m->busy||(m->events&&m->events->dispatching))
        return reply_error(req.operation,EG_MGMT_BUSY,reply,capacity,written);
    const eg_management_operation_t *op=eg_management_find(m,req.operation);
    if(!op)return reply_error(req.operation,EG_MGMT_NOT_FOUND,reply,capacity,written);
    const uint16_t mask=op->access==EG_MGMT_WRITE?a->store.value.write_groups:a->store.value.read_groups;
    if(!(mask&EG_MGMT_GROUP(op->group)))
        return reply_error(req.operation,EG_MGMT_DENIED,reply,capacity,written);
    if(capacity<EG_MANAGEMENT_API_RESPONSE_HEADER+(size_t)op->response_max)
        return reply_error(req.operation,EG_MGMT_INVALID,reply,capacity,written);
    /* This is an authenticated, policy-filtered internal owner call.
     * The raw EG_MGMT_REMOTE admission path remains fail closed. */
    uint32_t id;
    eg_management_code_t code=eg_management_submit(m,EG_MGMT_LOCAL,req.operation,req.data,req.length,&id);
    if(code)return reply_error(req.operation,code,reply,capacity,written);
    code=eg_management_pump(m);
    eg_management_result_t result;
    if(!eg_management_query(m,id,&result)||result.state!=EG_MGMT_COMPLETE){
        /* Under the single-owner contract this cannot occur after submit.
         * Do not intentionally leave an unexecuted remote request behind. */
        (void)eg_management_cancel(m,id);
        return reply_error(req.operation,EG_MGMT_BUSY,reply,capacity,written);
    }
    if(!eg_management_api_encode(req.operation,code,result.handler_error,result.value.bytes,
        result.value.length,reply,capacity,written))return EG_MGMT_INVALID;
    return code;
}
