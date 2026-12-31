#include "eg_management.h"
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_management_t)<=160,"management resident state budget");
_Static_assert(sizeof(eg_management_operation_t)<=24,"immutable operation budget");
#endif
_Static_assert(EG_MGMT_GROUP_COUNT<=16,"management group mask capacity");

static bool mutable(const eg_management_t *m)
{
    return m && m->initialized && !m->busy && !(m->events && m->events->dispatching);
}

static bool policy_valid(eg_management_policy_t p)
{
    return !(p.read_groups & ~EG_MGMT_ALL_GROUPS) &&
           !(p.write_groups & ~p.read_groups);
}

eg_management_code_t eg_management_init(eg_management_t *m,const eg_management_operation_t *ops,
    size_t count,eg_capabilities_t *caps,const eg_event_bus_t *events)
{
    if(!m||!caps||count>EG_MANAGEMENT_LIMIT||(count&&!ops))return EG_MGMT_INVALID;
    if(m->initialized||m->busy||(events&&events->dispatching)||
       !(caps->compiled&EG_CAP_MANAGEMENT)||(caps->ready&EG_CAP_MANAGEMENT))return EG_MGMT_NOT_READY;
    for(size_t i=0;i<count;++i){
        const eg_management_operation_t *op=&ops[i];
        if(!op->id||!op->name||!op->name[0]||!op->handle||op->group>=EG_MGMT_GROUP_COUNT||
           op->access>EG_MGMT_WRITE||op->request_size>EG_MANAGEMENT_BYTES||
           op->response_max>EG_MANAGEMENT_BYTES||(op->required&~EG_CAP_KNOWN_MASK))
            return EG_MGMT_INVALID;
        for(size_t j=0;j<i;++j)
            if(ops[j].id==op->id||!strcmp(ops[j].name,op->name))return EG_MGMT_INVALID;
    }
    if(!eg_capabilities_set_ready(caps,EG_CAP_MANAGEMENT,true))return EG_MGMT_NOT_READY;
    uint32_t sequence=m->sequence; /* never alias a token after local restart */
    *m=(eg_management_t){.catalog=ops,.caps=caps,.events=events,.count=(uint8_t)count,
        .policy={.read_groups=EG_MGMT_GROUP(EG_MGMT_SYSTEM),.enabled=true},
        .sequence=sequence,.initialized=true};
    return EG_MGMT_OK;
}

eg_management_code_t eg_management_shutdown(eg_management_t *m)
{
    if(!m)return EG_MGMT_INVALID;
    if(!m->initialized)return EG_MGMT_OK;
    if(!mutable(m))return EG_MGMT_BUSY;
    if(!eg_capabilities_set_ready(m->caps,EG_CAP_MANAGEMENT,false))return EG_MGMT_NOT_READY;
    /* Pending work has never run; synchronous handlers cannot be interrupted. */
    uint32_t sequence=m->sequence;
    *m=(eg_management_t){.sequence=sequence};
    return EG_MGMT_OK;
}

size_t eg_management_count(const eg_management_t *m)
{return m&&m->initialized?m->count:0;}

const eg_management_operation_t *eg_management_at(const eg_management_t *m,size_t i)
{return i<eg_management_count(m)?&m->catalog[i]:NULL;}

const eg_management_operation_t *eg_management_find(const eg_management_t *m,uint16_t id)
{
    for(size_t i=0;i<eg_management_count(m);++i)
        if(m->catalog[i].id==id)return &m->catalog[i];
    return NULL;
}

eg_management_code_t eg_management_availability(const eg_management_t *m,uint16_t id,
    eg_management_source_t source)
{
    if(source!=EG_MGMT_LOCAL)return EG_MGMT_DENIED;
    if(!m||!m->initialized||!(m->caps->ready&EG_CAP_MANAGEMENT))return EG_MGMT_NOT_READY;
    if(!m->policy.enabled)return EG_MGMT_DENIED;
    const eg_management_operation_t *op=eg_management_find(m,id);
    if(!op)return EG_MGMT_NOT_FOUND;
    uint16_t mask=op->access==EG_MGMT_WRITE?m->policy.write_groups:m->policy.read_groups;
    if(!(mask&EG_MGMT_GROUP(op->group)))return EG_MGMT_DENIED;
    if((m->caps->ready&op->required)!=op->required)return EG_MGMT_UNAVAILABLE;
    return EG_MGMT_OK;
}

eg_management_code_t eg_management_set_policy(eg_management_t *m,eg_management_policy_t policy)
{
    if(!policy_valid(policy))return EG_MGMT_INVALID;
    if(!m||!m->initialized)return EG_MGMT_NOT_READY;
    if(!mutable(m))return EG_MGMT_BUSY;
    m->policy=policy;
    return EG_MGMT_OK;
}

eg_management_code_t eg_management_submit(eg_management_t *m,eg_management_source_t source,
    uint16_t operation,const void *data,size_t length,uint32_t *token)
{
    if(!token)return EG_MGMT_INVALID;
    *token=0;
    if(length>EG_MANAGEMENT_BYTES||(length&&!data))return EG_MGMT_INVALID;
    eg_management_code_t code=eg_management_availability(m,operation,source);
    if(code)return code;
    if(!mutable(m)||m->result.state==EG_MGMT_PENDING)return EG_MGMT_BUSY;
    const eg_management_operation_t *op=eg_management_find(m,operation);
    if(length!=op->request_size)return EG_MGMT_INVALID;
    if(m->sequence==UINT32_MAX)return EG_MGMT_EXHAUSTED;
    m->result=(eg_management_result_t){.token=++m->sequence,.operation=operation,.state=EG_MGMT_PENDING};
    if(length)memcpy(m->result.value.bytes,data,length);
    *token=m->result.token;
    return EG_MGMT_OK;
}

static void terminal(eg_management_t *m,eg_management_code_t code,esp_err_t error)
{
    if(code) m->result.value=(eg_management_value_t){0};
    m->result.handler_error=error;
    m->result.code=(uint8_t)code;
    m->result.state=EG_MGMT_COMPLETE;
}

eg_management_code_t eg_management_pump(eg_management_t *m)
{
    if(!m||!m->initialized)return EG_MGMT_NOT_READY;
    if(!mutable(m))return EG_MGMT_BUSY;
    if(m->result.state!=EG_MGMT_PENDING)return EG_MGMT_OK;
    eg_management_code_t code=eg_management_availability(m,m->result.operation,EG_MGMT_LOCAL);
    if(code){terminal(m,code,ESP_OK);return code;}
    const eg_management_operation_t *op=eg_management_find(m,m->result.operation);
    m->busy=true;m->result.state=EG_MGMT_RUNNING;
    eg_management_value_t value={0};
    esp_err_t error=op->handle(op->context,m->result.value.bytes,op->request_size,&value);
    if(!error&&value.length>op->response_max)error=ESP_ERR_INVALID_SIZE;
    if(!error){
        m->result.value=(eg_management_value_t){.length=value.length};
        memcpy(m->result.value.bytes,value.bytes,value.length);
    }
    code=error?EG_MGMT_HANDLER_ERROR:EG_MGMT_OK;
    terminal(m,code,error);
    m->busy=false;
    return code;
}

bool eg_management_query(const eg_management_t *m,uint32_t token,eg_management_result_t *out)
{
    if(!out)return false;
    *out=(eg_management_result_t){0};
    if(!m||!m->initialized||!token||m->result.token!=token)return false;
    if(m->result.state==EG_MGMT_COMPLETE)*out=m->result;
    else {
        out->token=token;
        out->operation=m->result.operation;
        out->state=m->result.state;
    }
    return true;
}

eg_management_code_t eg_management_cancel(eg_management_t *m,uint32_t token)
{
    if(!m||!m->initialized)return EG_MGMT_NOT_READY;
    if(!mutable(m))return EG_MGMT_BUSY;
    if(!token||m->result.token!=token||m->result.state!=EG_MGMT_PENDING)return EG_MGMT_NOT_FOUND;
    terminal(m,EG_MGMT_CANCELLED,ESP_OK);
    return EG_MGMT_OK;
}

bool eg_management_quiescent(const eg_management_t *m)
{
    return m&&m->initialized&&(m->caps->ready&EG_CAP_MANAGEMENT)&&!m->busy&&
           m->result.state!=EG_MGMT_PENDING&&m->result.state!=EG_MGMT_RUNNING;
}

esp_err_t eg_management_capabilities(void *ctx,const uint8_t *request,size_t length,eg_management_value_t *out)
{
    (void)request;
    if(!ctx||!out||length)return ESP_ERR_INVALID_ARG;
    const eg_capabilities_t *caps=ctx;
    const uint32_t masks[]={caps->silicon,caps->board,caps->compiled,caps->ready};
    for(unsigned i=0;i<4;++i)
        for(unsigned j=0;j<4;++j)out->bytes[4*i+j]=(uint8_t)(masks[i]>>(8*j));
    out->length=16;
    return ESP_OK;
}
