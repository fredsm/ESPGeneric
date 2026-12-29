#include "eg_server.h"
#include "sdkconfig.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <string.h>

bool eg_http_local_address(const eg_server_t *s,httpd_req_t *r)
{
    if(!s||!r||!s->ip)return false;
    struct sockaddr_storage addr={0};socklen_t len=sizeof(addr);
    if(lwip_getsockname(httpd_req_to_sockfd(r),(struct sockaddr *)&addr,&len)!=0)return false;
    if(addr.ss_family==AF_INET&&len>=sizeof(struct sockaddr_in)){
        const struct sockaddr_in *v4=(const struct sockaddr_in *)&addr;
        return v4->sin_addr.s_addr==s->ip;
    }
#if CONFIG_LWIP_IPV6
    if(addr.ss_family==AF_INET6&&len>=sizeof(struct sockaddr_in6)){
        const struct sockaddr_in6 *v6=(const struct sockaddr_in6 *)&addr;
        const uint8_t *b=(const uint8_t *)&v6->sin6_addr;
        static const uint8_t prefix[12]={0,0,0,0,0,0,0,0,0,0,255,255};
        return !memcmp(b,prefix,12)&&!memcmp(b+12,&s->ip,4);
    }
#endif
    return false;
}
httpd_config_t eg_http_config(uint16_t port)
{
    httpd_config_t c=HTTPD_DEFAULT_CONFIG();
    c.server_port=port;c.max_open_sockets=1;c.max_uri_handlers=2;c.max_resp_headers=4;
    c.backlog_conn=1;c.lru_purge_enable=false;c.recv_wait_timeout=2;c.send_wait_timeout=2;
    c.max_req_hdr_len=512;c.max_uri_len=64;
    return c;
}
esp_err_t eg_http_reply(httpd_req_t *r,const char *status,const char *type,const void *bytes,size_t len)
{
    if(httpd_resp_set_status(r,status)!=ESP_OK||httpd_resp_set_type(r,type)!=ESP_OK||
       httpd_resp_set_hdr(r,"Connection","close")!=ESP_OK||
       httpd_resp_set_hdr(r,"Cache-Control","no-store")!=ESP_OK)return ESP_FAIL;
    (void)httpd_resp_send(r,bytes,(ssize_t)len);
    /* ESP-IDF closes the session when a handler returns failure.
     * One response per connection; no idle keepalive/session table. */
    return ESP_FAIL;
}
static esp_err_t health(httpd_req_t *r)
{
    if(!eg_http_local_address(r->user_ctx,r))return ESP_FAIL;
    if(r->content_len)return eg_http_reply(r,"400 Bad Request","text/plain","",0);
    return eg_http_reply(r,"200 OK","text/plain","ok",2);
}
esp_err_t eg_http_register_health(eg_server_t *s)
{
    const httpd_uri_t uri={.uri="/healthz",.method=HTTP_GET,.handler=health,.user_ctx=s};
    return httpd_register_uri_handler(s->handle,&uri);
}
static esp_err_t start(eg_server_t *s,void *ctx,uint16_t port)
{
    (void)ctx;httpd_config_t c=eg_http_config(port);c.max_uri_handlers=1;
    esp_err_t e=httpd_start(&s->handle,&c);
    return e?e:eg_http_register_health(s);
}
static esp_err_t stop(eg_server_t *s,void *ctx)
{(void)ctx;return s->handle?httpd_stop(s->handle):ESP_OK;}
static const eg_server_backend_t backend={.start=start,.stop=stop};
esp_err_t eg_server_http_start(eg_server_t *s,unsigned kind,uint16_t port)
{return eg_server_start(s,kind,port,&backend,NULL);}
