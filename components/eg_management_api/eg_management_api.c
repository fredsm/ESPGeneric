#include "eg_management_api.h"
#include <string.h>

bool eg_management_api_decode(const uint8_t *wire,size_t size,eg_management_api_request_t *out)
{
    if(!out)return false;
    *out=(eg_management_api_request_t){0};
    if(!wire||size<EG_MANAGEMENT_API_REQUEST_HEADER||size>EG_MANAGEMENT_API_REQUEST_MAX||
       wire[0]!=EG_MANAGEMENT_API_VERSION||wire[3]>EG_MANAGEMENT_BYTES||
       size!=EG_MANAGEMENT_API_REQUEST_HEADER+(size_t)wire[3])return false;
    uint16_t op=(uint16_t)(wire[1]|((uint16_t)wire[2]<<8));
    if(!op)return false;
    *out=(eg_management_api_request_t){.data=wire+EG_MANAGEMENT_API_REQUEST_HEADER,
        .operation=op,.length=wire[3]};
    return true;
}

bool eg_management_api_encode(uint16_t op,eg_management_code_t code,esp_err_t error,
    const uint8_t *payload,size_t length,uint8_t *reply,size_t capacity,size_t *written)
{
    if(!written)return false;
    *written=0;
    if(!reply||length>EG_MANAGEMENT_BYTES||capacity<EG_MANAGEMENT_API_RESPONSE_HEADER+length||
       (unsigned)code>EG_MGMT_CANCELLED||(length&&!payload)||
       (code==EG_MGMT_OK&&!op)||(code!=EG_MGMT_OK&&length)||
       ((code==EG_MGMT_HANDLER_ERROR)!=(error!=ESP_OK)))return false;
    if(length)memmove(reply+EG_MANAGEMENT_API_RESPONSE_HEADER,payload,length);
    reply[0]=EG_MANAGEMENT_API_VERSION;reply[1]=(uint8_t)code;
    reply[2]=(uint8_t)op;reply[3]=(uint8_t)(op>>8);
    for(unsigned i=0;i<4;++i)reply[4+i]=(uint8_t)((uint32_t)error>>(8*i));
    reply[8]=(uint8_t)length;
    *written=EG_MANAGEMENT_API_RESPONSE_HEADER+length;
    return true;
}
