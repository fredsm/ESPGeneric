#include "eg_management_local.h"
#include <string.h>

eg_management_code_t eg_management_local_read(eg_management_t *m,const char *name,
                                               eg_management_result_t *out)
{
    if(!out)return EG_MGMT_INVALID;
    *out=(eg_management_result_t){0};
    if(!m||!m->initialized)return EG_MGMT_NOT_READY;
    if(!name||!name[0])return EG_MGMT_INVALID;
    for(size_t i=0;i<eg_management_count(m);++i){
        const eg_management_operation_t *op=eg_management_at(m,i);
        if(strcmp(op->name,name))continue;
        if(op->access!=EG_MGMT_READ)return EG_MGMT_DENIED;
        if(op->request_size)return EG_MGMT_INVALID;
        uint32_t token;
        eg_management_code_t code=eg_management_submit(m,EG_MGMT_LOCAL,op->id,NULL,0,&token);
        if(code)return code;
        code=eg_management_pump(m);
        if(!eg_management_query(m,token,out)||out->state!=EG_MGMT_COMPLETE)
            return EG_MGMT_HANDLER_ERROR;
        return code;
    }
    return EG_MGMT_NOT_FOUND;
}
