#include "recovery_https.h"
#include "esp_timer.h"
#include <string.h>
static bool eq(const char *a,const char *b)
{
    if(!a||!b)return false;
    while(*a&&*b){char x=*a++,y=*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return false;}
    return !*a&&!*b;
}
static esp_err_t check(eg_rec_http_t *h)
{
    if(esp_timer_get_time()-h->start>=INT64_C(120000000))return ESP_ERR_TIMEOUT;
    esp_netif_ip_info_t ip;
    return h->iface&&esp_netif_get_default_netif()==h->iface&&esp_netif_is_netif_up(h->iface)&&
        !esp_netif_get_ip_info(h->iface,&ip)&&ip.ip.addr==h->ip?ESP_OK:ESP_ERR_INVALID_STATE;
}
static esp_err_t header(esp_http_client_event_t *event)
{
    eg_rec_http_t *h=event->user_data;
    if(event->event_id==HTTP_EVENT_ON_HEADER){
        if(eq(event->header_key,"content-length")){if(h->length_seen)h->bad_header=true;h->length_seen=true;}
        else if(eq(event->header_key,"transfer-encoding"))h->bad_header=true;
        else if(eq(event->header_key,"content-encoding")){if(h->encoding_seen||!eq(event->header_value,"identity"))h->bad_header=true;h->encoding_seen=true;}
    }
    return ESP_OK;
}
esp_err_t eg_rec_http_open(eg_rec_http_t *h,esp_netif_t *iface,const char *url,const char *ca,size_t ca_size,uint32_t expected)
{
    if(!h||h->client||!iface||!url||strncmp(url,"https://",8)||!ca||ca_size<2||ca_size>8192||!expected)return ESP_ERR_INVALID_ARG;
    *h=(eg_rec_http_t){.iface=iface,.start=esp_timer_get_time()};
    esp_netif_ip_info_t ip;esp_err_t e=esp_netif_get_ip_info(iface,&ip);if(e||!ip.ip.addr)return ESP_ERR_INVALID_STATE;
    h->ip=ip.ip.addr;
    if((e=check(h))||(e=esp_netif_get_netif_impl_name(iface,h->ifname.ifr_name)))return e;
    if(!h->ifname.ifr_name[0])return ESP_ERR_INVALID_STATE;
    const esp_http_client_config_t cfg={.url=url,.cert_pem=ca,.cert_len=ca_size,.transport_type=HTTP_TRANSPORT_OVER_SSL,
        .method=HTTP_METHOD_GET,.timeout_ms=3000,.disable_auto_redirect=true,.buffer_size=1024,.buffer_size_tx=512,
        .if_name=&h->ifname,.event_handler=header,.user_data=h};
    h->client=esp_http_client_init(&cfg);if(!h->client)return ESP_ERR_NO_MEM;
    if((e=esp_http_client_set_header(h->client,"Accept-Encoding","identity"))||(e=esp_http_client_open(h->client,0))||(e=check(h)))return e;
    int64_t length=esp_http_client_fetch_headers(h->client);
    if((e=check(h)))return e;
    if(esp_http_client_get_transport_type(h->client)!=HTTP_TRANSPORT_OVER_SSL||esp_http_client_get_status_code(h->client)!=200||
       !h->length_seen||h->bad_header||esp_http_client_is_chunked_response(h->client))return ESP_ERR_INVALID_RESPONSE;
    return length==(int64_t)expected&&esp_http_client_get_content_length(h->client)==length?ESP_OK:ESP_ERR_INVALID_SIZE;
}
esp_err_t eg_rec_http_read(void *ctx,void *data,size_t n)
{
    eg_rec_http_t *h=ctx;uint8_t *p=data;if(!h||!h->client||!data||!n||n>1024)return ESP_ERR_INVALID_ARG;
    while(n){esp_err_t e=check(h);if(e)return e;int got=esp_http_client_read(h->client,(char *)p,(int)n);if(got<=0||(size_t)got>n)return ESP_ERR_INVALID_RESPONSE;p+=got;n-=(size_t)got;}
    return check(h);
}
esp_err_t eg_rec_http_complete(eg_rec_http_t *h)
{
    if(!h||!h->client||!esp_http_client_is_complete_data_received(h->client))return ESP_ERR_INVALID_RESPONSE;
    return check(h);
}
esp_err_t eg_rec_http_close(eg_rec_http_t *h)
{
    if(!h||!h->client)return ESP_OK;
    esp_err_t e=esp_http_client_cleanup(h->client);h->client=NULL;return e;
}
