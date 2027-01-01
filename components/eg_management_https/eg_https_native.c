#include "eg_management_https.h"
#if defined(EG_LIMIT_SESSIONS_MAX) || defined(EG_LIMIT_HTTPS_MAX)
#include "eg_workload.h"
#endif
#include "esp_https_server.h"
#include "mbedtls/platform_util.h"
#include <string.h>

#define EG_HTTPS_WAIT_MS 2000
#define EG_HTTPS_IDENTITY_LIMIT 4096
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_https_t)<=240,"HTTPS bridge resident budget");
#endif
static int nibble(char c)
{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
static bool credential(httpd_req_t *r,uint8_t *token)
{
    char h[72]={0};bool ok=false;
    if(httpd_req_get_hdr_value_len(r,"Authorization")==71&&
       httpd_req_get_hdr_value_str(r,"Authorization",h,sizeof(h))==ESP_OK&&!memcmp(h,"Bearer ",7)){
        ok=true;
        for(unsigned i=0;i<EG_AUTH_TOKEN_BYTES;++i){
            int a=nibble(h[7+2*i]),b=nibble(h[8+2*i]);
            if(a<0||b<0){ok=false;break;}
            token[i]=(uint8_t)((a<<4)|b);
        }
    }
    mbedtls_platform_zeroize(h,sizeof(h));return ok;
}
static esp_err_t empty(httpd_req_t *r,const char *status)
{return eg_http_reply(r,status,"text/plain","",0);}
static TickType_t deadline_ticks(void)
{
    TickType_t ticks=pdMS_TO_TICKS(EG_HTTPS_WAIT_MS);return ticks?ticks:1;
}
static esp_err_t api(httpd_req_t *r)
{
    eg_https_t *h=r->user_ctx;
    if(!eg_http_local_address(h->server,r))return ESP_FAIL;
#ifdef EG_LIMIT_SESSIONS_MAX
    if(!EG_WORK_ALLOWANCE(SESSIONS,1,EG_RESOURCE_COUNT,eg_work_pressure())){
        eg_work_refused(EG_REFUSE_HTTPS);
        return empty(r,"503 Service Unavailable");
    }
#endif
    if(r->content_len<EG_MANAGEMENT_API_REQUEST_HEADER||
       r->content_len>EG_MANAGEMENT_API_REQUEST_MAX||httpd_req_get_hdr_value_len(r,"Transfer-Encoding"))
        return empty(r,"400 Bad Request");
    char type[25]={0};
    if(httpd_req_get_hdr_value_str(r,"Content-Type",type,sizeof(type))!=ESP_OK||
       strcmp(type,"application/octet-stream"))return empty(r,"415 Unsupported Media Type");
    uint8_t token[EG_AUTH_TOKEN_BYTES]={0},frame[EG_MANAGEMENT_API_REQUEST_MAX]={0};
    if(!credential(r,token)){mbedtls_platform_zeroize(token,sizeof(token));return empty(r,"401 Unauthorized");}
    TickType_t start=xTaskGetTickCount(),limit=deadline_ticks();size_t used=0;
    size_t chunk=sizeof(frame);
#ifdef EG_LIMIT_HTTPS_MAX
    chunk=EG_WORK_ALLOWANCE(HTTPS,chunk,EG_RESOURCE_BYTES,eg_work_pressure());
#endif
    while(used<r->content_len&&(TickType_t)(xTaskGetTickCount()-start)<limit){
        size_t part=r->content_len-used;
        if(part>chunk)part=chunk;
        int n=httpd_req_recv(r,(char *)frame+used,part);
        if(n<=0||(size_t)n>part)break;
        used+=(size_t)n;
    }
    bool offered=false;
    if(used==r->content_len&&(TickType_t)(xTaskGetTickCount()-start)<limit){
        taskENTER_CRITICAL(&h->lock);
        offered=eg_https_exchange_offer(&h->exchange,token,frame,used);
        if(offered)h->offered_at=xTaskGetTickCount();
        taskEXIT_CRITICAL(&h->lock);
    }
    mbedtls_platform_zeroize(token,sizeof(token));mbedtls_platform_zeroize(frame,sizeof(frame));
    if(!offered)return empty(r,used==r->content_len?"503 Service Unavailable":"408 Request Timeout");
    uint8_t response[EG_MANAGEMENT_API_RESPONSE_MAX];size_t length=0;
    start=xTaskGetTickCount();
    for(;;){
        taskENTER_CRITICAL(&h->lock);
        bool received=eg_https_exchange_collect(&h->exchange,response,&length);
        bool open=h->exchange.accepting;
        TickType_t elapsed=(TickType_t)(xTaskGetTickCount()-start);
        if(!received&&(!open||elapsed>=limit))eg_https_exchange_timeout(&h->exchange);
        taskEXIT_CRITICAL(&h->lock);
        if(received){
            esp_err_t e=length?eg_http_reply(r,"200 OK","application/octet-stream",response,length):
                empty(r,"401 Unauthorized");
            mbedtls_platform_zeroize(response,sizeof(response));return e;
        }
        if(!open||elapsed>=limit)return empty(r,"503 Service Unavailable");
        /* A late signal for an abandoned request is harmless: recheck phase. */
        (void)xSemaphoreTake(h->done,limit-elapsed);
    }
}
static esp_err_t start(eg_server_t *s,void *ctx,uint16_t port)
{
    eg_https_t *h=ctx;
#ifdef EG_LIMIT_SESSIONS_MAX
    if(!EG_WORK_ALLOWANCE(SESSIONS,1,EG_RESOURCE_COUNT,eg_work_pressure())){
        eg_work_refused(EG_REFUSE_HTTPS);
        return ESP_ERR_NO_MEM;
    }
#endif
    h->lock=(portMUX_TYPE)portMUX_INITIALIZER_UNLOCKED;
    h->done=xSemaphoreCreateBinary();
    if(!h->done)return ESP_ERR_NO_MEM;
    eg_https_exchange_open(&h->exchange);
    httpd_ssl_config_t c=HTTPD_SSL_CONFIG_DEFAULT();
    c.httpd=eg_http_config(port);c.httpd.stack_size=10240;
    if(h->route){c.httpd.max_uri_handlers=3;c.httpd.max_req_hdr_len=1024;}
    c.port_secure=port;c.transport_mode=HTTPD_SSL_TRANSPORT_SECURE;
    c.servercert=h->identity.certificate;c.servercert_len=h->identity.certificate_len;
    c.prvtkey_pem=h->identity.key;c.prvtkey_len=h->identity.key_len;
    c.session_tickets=false;c.tls_handshake_timeout_ms=3000;
    esp_err_t e=httpd_ssl_start(&s->handle,&c);
    if(!e)e=eg_http_register_health(s);
    if(!e){
        const httpd_uri_t uri={.uri="/api/v1",.method=HTTP_POST,.handler=api,.user_ctx=h};
        e=httpd_register_uri_handler(s->handle,&uri);
    }
    if(!e&&h->route)e=h->route(s);
    return e;
}
static esp_err_t stop(eg_server_t *s,void *ctx)
{
    eg_https_t *h=ctx;
    if(h->done){
        taskENTER_CRITICAL(&h->lock);
        bool closed=eg_https_exchange_close(&h->exchange);
        taskEXIT_CRITICAL(&h->lock);
        if(!closed)return ESP_ERR_INVALID_STATE;
        (void)xSemaphoreGive(h->done);
    }
    esp_err_t e=s->handle?httpd_ssl_stop(s->handle):ESP_OK;
    if(e)return e; /* retain context/sem/identity until task quiescence confirmed */
    if(h->done)vSemaphoreDelete(h->done);
    mbedtls_platform_zeroize(h,sizeof(*h));
    return ESP_OK;
}
static void pump(eg_server_t *s,void *ctx)
{
    (void)s;eg_https_t *h=ctx;eg_https_exchange_t *x=&h->exchange;
    taskENTER_CRITICAL(&h->lock);
    if(x->phase==EG_HTTPS_PENDING&&
       (TickType_t)(xTaskGetTickCount()-h->offered_at)>=deadline_ticks())
        eg_https_exchange_timeout(x);
    bool pending=eg_https_exchange_take(x);
    taskEXIT_CRITICAL(&h->lock);
    if(!pending)return;
    size_t length=0;
    (void)eg_management_auth_execute(h->auth,h->management,EG_AUTH_CHANNEL_TLS,
        x->token,sizeof(x->token),x->request,x->request_len,x->response,sizeof(x->response),&length);
    taskENTER_CRITICAL(&h->lock);
    eg_https_exchange_complete(x,length);
    taskEXIT_CRITICAL(&h->lock);
    (void)xSemaphoreGive(h->done);
}
static const eg_server_backend_t backend={.start=start,.stop=stop,.pump=pump};
esp_err_t eg_server_https_start(eg_server_t *s,eg_https_t *h,unsigned kind,uint16_t port,
    eg_management_t *m,eg_management_auth_t *a,const eg_https_identity_t *id)
{return eg_server_https_start_route(s,h,kind,port,m,a,id,NULL);}
esp_err_t eg_server_https_start_route(eg_server_t *s,eg_https_t *h,unsigned kind,uint16_t port,
    eg_management_t *m,eg_management_auth_t *a,const eg_https_identity_t *id,eg_https_route_t route)
{
    if(!s||!h||!m||!a||!id||!id->certificate||!id->key||!id->certificate_len||!id->key_len||
       id->certificate_len>EG_HTTPS_IDENTITY_LIMIT||id->key_len>EG_HTTPS_IDENTITY_LIMIT)return ESP_ERR_INVALID_ARG;
    if(h->server||!eg_server_sleep_quiescent(s)||!m->initialized||!m->policy.enabled||
       !a->initialized||a->store.status!=EG_CONFIG_LOADED||!a->store.value.read_groups||
       !eg_auth_record_valid(&a->store.value))return ESP_ERR_INVALID_STATE;
    h->server=s;h->management=m;h->auth=a;h->identity=*id;h->route=route;
    esp_err_t e=eg_server_start(s,kind,port,&backend,h);
    if(e&&!s->quarantined)mbedtls_platform_zeroize(h,sizeof(*h));
    return e;
}
