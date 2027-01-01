#include "eg_ota_https_transport.h"
#ifndef EG_DISCOVERY_ONLY
#include "eg_ota_https.h"
#endif
#include "esp_http_client.h"
#include "esp_timer.h"
#include <string.h>
#include "lwip/sockets.h"

#ifdef EG_LIMIT_OTA_MAX
#include "eg_workload.h"
static size_t ota_chunk(void)
{
    size_t n=EG_WORK_ALLOWANCE(OTA,EG_OTA_HTTPS_BUFFER_BYTES,EG_RESOURCE_BYTES,eg_work_pressure());
    return n - n%16u;
}
#else
#define ota_chunk() EG_OTA_HTTPS_BUFFER_BYTES
#endif

#define IO_MS 3000
#define TOTAL_US INT64_C(120000000)
typedef struct {
    eg_network_t *net;
    esp_netif_t *iface;
    int64_t start;
    uint32_t generation, ip;
    unsigned kind, owner;
    struct ifreq ifname;
    bool leased, bad_header, length_seen, encoding_seen;
} transfer_t;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(transfer_t)<=96,"HTTPS OTA temporary coordination budget");
#endif

static bool eq(const char *a,const char *b)
{
    if(!a||!b)return false;
    for(;*a&&*b;++a,++b){
        char x=*a,y=*b;
        if(x>='A'&&x<='Z')x=(char)(x+32);
        if(y>='A'&&y<='Z')y=(char)(y+32);
        if(x!=y)return false;
    }
    return !*a&&!*b;
}
static bool url_ok(const char *url)
{
    if(!url)return false;
    size_t n=0;while(n<=EG_OTA_HTTPS_URL_MAX&&url[n])++n;
    if(n<9||n>EG_OTA_HTTPS_URL_MAX||memcmp(url,"https://",8))return false;
    bool authority=true,host=false;
    for(size_t i=8;i<n;++i){
        char c=url[i];
        if((unsigned char)c<=32||(unsigned char)c>=127||c=='#'||c=='\\')return false;
        if(authority){
            if(c=='/'||c=='?'){authority=false;continue;}
            if(c=='@')return false;
            host=true;
        }
    }
    return host;
}
static bool snapshot(transfer_t *t,eg_conn_status_t *c,eg_net_status_t *n)
{
    uint8_t preferred,actual;
    if(eg_conn_status(t->net->connections,t->kind,c)||c->state!=EG_CONN_READY||
       c->mode==EG_CONN_OFF||!c->generation||
       eg_net_status(t->net,t->kind,n)||n->state!=EG_NET_IP||!n->ip.ip.addr||
       n->generation!=c->generation||
       eg_net_route(t->net,&preferred,&actual)||actual!=t->kind)return false;
    esp_netif_t *iface=esp_netif_get_default_netif();
    esp_netif_ip_info_t ip;
    if(!iface||!esp_netif_is_netif_up(iface)||esp_netif_get_ip_info(iface,&ip)||
       ip.ip.addr!=n->ip.ip.addr)return false;
    for(unsigned i=0;i<EG_NET_LIMIT;++i){
        const eg_net_slot_t *s=&t->net->slots[i];
        if(s->netif==iface&&s->status.kind==t->kind&&s->status.generation==c->generation){
            if(t->iface&&t->iface!=iface)return false;
            t->iface=iface;return true;
        }
    }
    return false;
}
static esp_err_t check(transfer_t *t)
{
    if(esp_timer_get_time()-t->start>=TOTAL_US)return ESP_ERR_TIMEOUT;
    esp_err_t e=eg_net_pump(t->net,0);
    if(e)return e;
    eg_conn_status_t c;eg_net_status_t n;
    return snapshot(t,&c,&n)&&c.generation==t->generation&&n.ip.ip.addr==t->ip&&
           (c.owners&(UINT32_C(1)<<t->owner))?ESP_OK:ESP_ERR_INVALID_STATE;
}
static esp_err_t header(esp_http_client_event_t *event)
{
    transfer_t *t=event->user_data;
    if(event->event_id==HTTP_EVENT_ON_HEADER){
        if(eq(event->header_key,"content-length")){
            if(t->length_seen)t->bad_header=true;
            t->length_seen=true;
        }else if(eq(event->header_key,"transfer-encoding")){
            t->bad_header=true;
        }else if(eq(event->header_key,"content-encoding")){
            if(t->encoding_seen||!eq(event->header_value,"identity"))t->bad_header=true;
            t->encoding_seen=true;
        }
    }
    return ESP_OK;
}
static esp_err_t open_response(transfer_t *t,const eg_ota_https_config_t *cfg,
    const char *url,size_t expected,esp_http_client_handle_t *client)
{
    esp_err_t e=check(t);if(e)return e;
    t->bad_header=t->length_seen=t->encoding_seen=false;
    const esp_http_client_config_t conf={.url=url,.cert_pem=cfg->ca,.cert_len=cfg->ca_bytes,
        .transport_type=HTTP_TRANSPORT_OVER_SSL,.method=HTTP_METHOD_GET,
        .timeout_ms=IO_MS,.disable_auto_redirect=true,.buffer_size=(int)ota_chunk(),.buffer_size_tx=512,
        .if_name=&t->ifname,.event_handler=header,.user_data=t};
    *client=esp_http_client_init(&conf);
    if(!*client)return ESP_ERR_NO_MEM;
    if((e=esp_http_client_set_header(*client,"Accept-Encoding","identity")))return e;
    if((e=esp_http_client_open(*client,0)))return e;
    if((e=check(t)))return e;
    int64_t length=esp_http_client_fetch_headers(*client);
    if(length<0)return ESP_ERR_INVALID_RESPONSE;
    if((e=check(t)))return e;
    if(esp_http_client_get_transport_type(*client)!=HTTP_TRANSPORT_OVER_SSL||
       esp_http_client_get_status_code(*client)!=200||t->bad_header||!t->length_seen||
       esp_http_client_is_chunked_response(*client))return ESP_ERR_INVALID_RESPONSE;
    return length==(int64_t)expected&&esp_http_client_get_content_length(*client)==length?
           ESP_OK:ESP_ERR_INVALID_SIZE;
}
static esp_err_t read_exact(transfer_t *t,esp_http_client_handle_t c,uint8_t *buf,size_t length)
{
    size_t offset=0;
    while(offset<length){
        esp_err_t e=check(t);if(e)return e;
        int got=esp_http_client_read(c,(char *)buf+offset,(int)(length-offset));
        if(got<=0||(size_t)got>length-offset)return ESP_ERR_INVALID_RESPONSE;
        offset+=(size_t)got;
    }
    return check(t);
}
static esp_err_t dispose(esp_http_client_handle_t *client)
{
    if(!*client)return ESP_OK;
    /* Pinned SDK cleanup closes and consumes a non-null client. */
    esp_err_t e=esp_http_client_cleanup(*client);
    *client=NULL;return e;
}
static esp_err_t acquire(transfer_t *t,eg_network_t *net,unsigned kind,unsigned owner,bool borrow)
{
    if(!net->initialized||!net->running||net->busy||!net->connections||
       net->connections->busy||net->owner!=xTaskGetCurrentTaskHandle()||
       (net->events&&net->events->dispatching)||
       (net->connections->events&&net->connections->events->dispatching))return ESP_ERR_INVALID_STATE;
    *t=(transfer_t){.net=net,.kind=kind,.owner=owner,.start=esp_timer_get_time()};
    eg_conn_status_t c;eg_net_status_t n;
    esp_err_t e=eg_net_pump(net,0);
    if(e)return e;
    if(!snapshot(t,&c,&n)||!!(c.owners&(UINT32_C(1)<<owner))!=borrow||
       (!c.owners&&c.mode!=EG_CONN_ON))return ESP_ERR_INVALID_STATE;
    t->generation=c.generation;t->ip=n.ip.ip.addr;
    if((e=esp_netif_get_netif_impl_name(t->iface,t->ifname.ifr_name)))return e;
    if(!t->ifname.ifr_name[0])return ESP_ERR_INVALID_STATE;
    if(borrow)return ESP_OK;
    e=eg_conn_request(net->connections,kind,owner);
    t->leased=!e;return e;
}
/* Read-only transport shared with the single-slot application. */
esp_err_t eg_ota_https_fetch_manifest(eg_network_t *net,unsigned kind,unsigned owner,
    const eg_ota_https_config_t *cfg,uint8_t manifest[EG_FIRMWARE_MANIFEST_BYTES])
{
    if(!net||!cfg||!manifest||!url_ok(cfg->manifest_url)||!cfg->ca||!cfg->ca_bytes||
       cfg->ca_bytes>EG_OTA_HTTPS_CA_MAX||(kind!=EG_CONN_STA&&kind!=EG_CONN_ETHERNET)||
       owner>=EG_CONN_OWNER_LIMIT)return ESP_ERR_INVALID_ARG;
    memset(manifest,0,EG_FIRMWARE_MANIFEST_BYTES);
    transfer_t t;
    esp_err_t e=acquire(&t,net,kind,owner,cfg->borrow_lease);if(e)return e;
    esp_http_client_handle_t client=NULL;
    e=open_response(&t,cfg,cfg->manifest_url,EG_FIRMWARE_MANIFEST_BYTES,&client);
    if(!e)e=read_exact(&t,client,manifest,EG_FIRMWARE_MANIFEST_BYTES);
    if(!e&&!esp_http_client_is_complete_data_received(client))e=ESP_ERR_INVALID_RESPONSE;
    esp_err_t cleanup=dispose(&client);
    if(!e)e=cleanup;
    if(!e)e=check(&t);
    cleanup=t.leased?eg_conn_release(net->connections,kind,owner):ESP_OK;
    if(!e)e=cleanup;
    if(e)memset(manifest,0,EG_FIRMWARE_MANIFEST_BYTES);
    return e;
}
#ifdef EG_FIRMWARE_SD_TRANSPORT
esp_err_t eg_ota_https_stream_image(eg_network_t *net,unsigned kind,unsigned owner,
    const eg_ota_https_config_t *cfg,uint32_t bytes,uint8_t scratch[EG_OTA_HTTPS_BUFFER_BYTES],
    eg_ota_https_sink_t sink,void *ctx)
{
    if(!net||!cfg||!scratch||!sink||!bytes||bytes>0x300000u||
       !url_ok(cfg->image_url)||!cfg->ca||!cfg->ca_bytes||
       cfg->ca_bytes>EG_OTA_HTTPS_CA_MAX||(kind!=EG_CONN_STA&&kind!=EG_CONN_ETHERNET)||
       owner>=EG_CONN_OWNER_LIMIT)return ESP_ERR_INVALID_ARG;
    transfer_t t;
    esp_err_t e=acquire(&t,net,kind,owner,cfg->borrow_lease);if(e)return e;
    esp_http_client_handle_t client=NULL;
    e=open_response(&t,cfg,cfg->image_url,bytes,&client);
    for(uint32_t off=0;!e&&off<bytes;){
        size_t n=bytes-off,limit=ota_chunk();
        if(n>limit)n=limit;
        e=read_exact(&t,client,scratch,n);
        if(!e)e=sink(ctx,scratch,n);
        if(!e)off+=(uint32_t)n;
    }
    if(!e&&!esp_http_client_is_complete_data_received(client))e=ESP_ERR_INVALID_RESPONSE;
    esp_err_t cleanup=dispose(&client);if(!e)e=cleanup;
    if(!e)e=check(&t);
    cleanup=t.leased?eg_conn_release(net->connections,kind,owner):ESP_OK;
    return e?e:cleanup;
}
#endif
#ifndef EG_DISCOVERY_ONLY
static void save_cleanup(eg_ota_https_result_t *r,esp_err_t e)
{if(e&&!r->cleanup_error)r->cleanup_error=e;}

esp_err_t eg_ota_https_download(eg_ota_t *ota,eg_network_t *net,unsigned kind,unsigned owner,
    const eg_ota_https_config_t *cfg,uint8_t scratch[EG_OTA_HTTPS_BUFFER_BYTES],
    eg_ota_https_result_t *r)
{
    if(!r)return ESP_ERR_INVALID_ARG;
    *r=(eg_ota_https_result_t){0};
    if(!ota||!net||!cfg||!scratch||!url_ok(cfg->manifest_url)||!url_ok(cfg->image_url)||
       !cfg->ca||!cfg->ca_bytes||cfg->ca_bytes>EG_OTA_HTTPS_CA_MAX||
       (kind!=EG_CONN_STA&&kind!=EG_CONN_ETHERNET)||owner>=EG_CONN_OWNER_LIMIT)
        return r->error=ESP_ERR_INVALID_ARG;
    eg_ota_status_t status;eg_ota_progress_t progress;
    if(!net->initialized||!net->running||net->busy||!net->connections||
       net->connections->busy||net->owner!=xTaskGetCurrentTaskHandle()||
       (net->events&&net->events->dispatching)||
       (net->connections->events&&net->connections->events->dispatching)||
       !eg_ota_status(ota,&status)||status.running_slot!=status.boot_slot||
       !eg_ota_progress(ota,&progress)||progress.state==EG_OTA_WRITING||
       progress.state==EG_OTA_QUARANTINED)return r->error=ESP_ERR_INVALID_STATE;
    transfer_t t;
    esp_err_t e=acquire(&t,net,kind,owner,cfg->borrow_lease);
    if(e)return r->error=e;
    uint8_t manifest[EG_OTA_MANIFEST_BYTES];
    esp_http_client_handle_t client=NULL;
    e=open_response(&t,cfg,cfg->manifest_url,sizeof(manifest),&client);
    if(!e)e=read_exact(&t,client,manifest,sizeof(manifest));
    if(!e&&!esp_http_client_is_complete_data_received(client))e=ESP_ERR_INVALID_RESPONSE;
    save_cleanup(r,dispose(&client));
    if(!e&&r->cleanup_error)e=r->cleanup_error;
    if(!e){
        e=eg_ota_begin(ota,manifest,sizeof(manifest),&r->token);
        if(e&&eg_ota_progress(ota,&progress)&&progress.state==EG_OTA_QUARANTINED)
            save_cleanup(r,progress.cleanup_error);
    }
    if(!e){
        if(!eg_ota_progress(ota,&progress)||progress.token!=r->token)e=ESP_ERR_INVALID_STATE;
        else r->image_bytes=progress.image_bytes;
    }
    if(!e)e=open_response(&t,cfg,cfg->image_url,r->image_bytes,&client);
    while(!e&&r->written_bytes<r->image_bytes){
        size_t count=r->image_bytes-r->written_bytes;
        size_t limit=ota_chunk();
        if(count>limit)count=limit;
        e=read_exact(&t,client,scratch,count);
        if(!e)e=eg_ota_write(ota,r->token,r->written_bytes,scratch,count);
        if(!e)r->written_bytes+=(uint32_t)count;
    }
    if(!e&&!esp_http_client_is_complete_data_received(client))e=ESP_ERR_INVALID_RESPONSE;
    save_cleanup(r,dispose(&client));
    if(!e&&r->cleanup_error)e=r->cleanup_error;
    if(!e)e=check(&t);
    if(!e)e=eg_ota_finish(ota,r->token);
    if(t.leased)save_cleanup(r,eg_conn_release(net->connections,kind,owner));
    if(!e&&r->cleanup_error)e=r->cleanup_error;
    if(e&&r->token&&eg_ota_progress(ota,&progress)&&progress.token==r->token){
        if(progress.state==EG_OTA_WRITING||progress.state==EG_OTA_STAGED)
            save_cleanup(r,eg_ota_cancel(ota,r->token));
        else save_cleanup(r,progress.cleanup_error);
    }
    r->error=e;return e;
}

#endif
