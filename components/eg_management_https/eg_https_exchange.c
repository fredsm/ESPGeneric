#include "eg_https_exchange.h"
#include "mbedtls/platform_util.h"
#include <string.h>

static void clear(eg_https_exchange_t *x)
{
    bool accepting=x->accepting;
    mbedtls_platform_zeroize(x,sizeof(*x));x->accepting=accepting;
}
void eg_https_exchange_open(eg_https_exchange_t *x)
{mbedtls_platform_zeroize(x,sizeof(*x));x->accepting=true;}
bool eg_https_exchange_offer(eg_https_exchange_t *x,const uint8_t *token,const uint8_t *request,size_t n)
{
    if(!x->accepting||x->phase!=EG_HTTPS_EMPTY||!token||!request||
       n<EG_MANAGEMENT_API_REQUEST_HEADER||n>EG_MANAGEMENT_API_REQUEST_MAX)return false;
    memcpy(x->token,token,sizeof(x->token));memcpy(x->request,request,n);
    x->request_len=(uint8_t)n;x->phase=EG_HTTPS_PENDING;return true;
}
bool eg_https_exchange_take(eg_https_exchange_t *x)
{
    if(!x->accepting||x->phase!=EG_HTTPS_PENDING)return false;
    x->phase=EG_HTTPS_RUNNING;return true;
}
void eg_https_exchange_complete(eg_https_exchange_t *x,size_t n)
{
    if(x->phase==EG_HTTPS_ABANDONED){clear(x);return;}
    if(x->phase!=EG_HTTPS_RUNNING)return;
    mbedtls_platform_zeroize(x->token,sizeof(x->token));
    mbedtls_platform_zeroize(x->request,sizeof(x->request));x->request_len=0;
    x->response_len=(uint8_t)(n<=sizeof(x->response)?n:0);x->phase=EG_HTTPS_DONE;
}
bool eg_https_exchange_collect(eg_https_exchange_t *x,uint8_t *out,size_t *n)
{
    *n=0;if(x->phase!=EG_HTTPS_DONE)return false;
    *n=x->response_len;if(*n)memcpy(out,x->response,*n);clear(x);return true;
}
void eg_https_exchange_timeout(eg_https_exchange_t *x)
{
    if(x->phase==EG_HTTPS_RUNNING)x->phase=EG_HTTPS_ABANDONED;
    else if(x->phase!=EG_HTTPS_ABANDONED)clear(x);
}
bool eg_https_exchange_close(eg_https_exchange_t *x)
{
    x->accepting=false;
    if(x->phase==EG_HTTPS_RUNNING||x->phase==EG_HTTPS_ABANDONED)return false;
    clear(x);return true;
}
