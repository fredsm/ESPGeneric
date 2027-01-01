#include "eg_ota_https.h"
#include "esp_http_client.h"
#include "esp_timer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define OWNER 23
#define OTHER 3
#define IMAGE 2064
enum { GOOD, BAD_TLS, REDIRECT, SHORT_MANIFEST, BAD_SIG, BAD_IMAGE_SIZE,
       CHUNKED, COMPRESSED, DUPLICATE, NO_LENGTH, READ_FAIL, INCOMPLETE,
       LINK_LOST, ROUTE_LOST, IP_CHANGED, TIMEOUT, WRITE_FAIL, FINISH_FAIL,
       CLEANUP_FAIL, RELEASE_FAIL, QUARANTINED, INIT_FAIL, BEGIN_QUARANTINE };
static unsigned fault,kind,opened,closed,leases,releases;
static bool image_only;
#ifdef EG_SERVICES_TEST
#include "eg_ota_activation.h"
static uint8_t manifest_data[EG_OTA_MANIFEST_BYTES], image_data[IMAGE];
void service_image(uint8_t *,uint8_t *,uint32_t);
#else
static unsigned writes,begins,finishes,cancels;
static bool sink_failure;
static unsigned streamed;
#endif
static int64_t clock_us;
static eg_connectivity_t conn;
static eg_network_t net;
static esp_netif_t iface;
static eg_conn_status_t cs;
static eg_net_status_t ns;
#ifndef EG_SERVICES_TEST
static eg_ota_progress_t progress;
static eg_ota_t ota;
#endif
static uint8_t scratch[EG_OTA_HTTPS_BUFFER_BYTES];
static struct http {
    esp_http_client_config_t cfg;
    unsigned number,pos,length;
} http;
static const eg_ota_https_config_t cfg={"https://release.example/manifest","https://release.example/image","ca",3,false};

TaskHandle_t xTaskGetCurrentTaskHandle(void){return &net;}
int64_t esp_timer_get_time(void){return clock_us;}
esp_netif_t *esp_netif_get_default_netif(void){return fault==ROUTE_LOST&&(opened==2||image_only)&&http.pos?NULL:&iface;}
bool esp_netif_is_netif_up(esp_netif_t *n){return n==&iface;}
esp_err_t esp_netif_get_ip_info(esp_netif_t *n,esp_netif_ip_info_t *ip){assert(n==&iface);*ip=ns.ip;if(fault==IP_CHANGED&&(opened==2||image_only)&&http.pos)ip->ip.addr++;return ESP_OK;}
esp_err_t esp_netif_get_netif_impl_name(esp_netif_t *n,char *name){assert(n==&iface);strcpy(name,"en0");return ESP_OK;}
esp_err_t eg_conn_status(const eg_connectivity_t *c,unsigned k,eg_conn_status_t *o)
{assert(c==&conn&&k==kind);*o=cs;return ESP_OK;}
esp_err_t eg_net_status(const eg_network_t *n,unsigned k,eg_net_status_t *o)
{assert(n==&net&&k==kind);*o=ns;return ESP_OK;}
esp_err_t eg_net_route(const eg_network_t *n,uint8_t *p,uint8_t *a)
{assert(n==&net);*p=*a=(uint8_t)kind;return ESP_OK;}
esp_err_t eg_net_pump(eg_network_t *n,TickType_t ticks)
{assert(n==&net&&!ticks);if(fault==LINK_LOST&&(opened==2||image_only)&&http.pos)cs.state=EG_CONN_FAILED;return ESP_OK;}
esp_err_t eg_conn_request(eg_connectivity_t *c,unsigned k,unsigned id)
{
#ifdef EG_SERVICES_TEST
    if(id==20){assert(c==&conn&&k==kind&&!(cs.owners&(1u<<id)));cs.owners|=1u<<id;return ESP_OK;}
#endif
    assert(c==&conn&&k==kind&&id==OWNER&&!(cs.owners&(1u<<id)));++leases;cs.owners|=1u<<id;return ESP_OK;
}
esp_err_t eg_conn_release(eg_connectivity_t *c,unsigned k,unsigned id)
{
#ifdef EG_SERVICES_TEST
    if(id==20){assert(c==&conn&&k==kind&&(cs.owners&(1u<<id)));cs.owners&=~(1u<<id);return ESP_OK;}
#endif
    assert(c==&conn&&k==kind&&id==OWNER&&(cs.owners&(1u<<id)));++releases;cs.owners&=~(1u<<id);return fault==RELEASE_FAIL?ESP_FAIL:ESP_OK;
}
#ifndef EG_SERVICES_TEST
bool eg_ota_status(const eg_ota_t *o,eg_ota_status_t *s)
{assert(o==&ota);*s=(eg_ota_status_t){.slot_bytes=EG_OTA_SLOT_BYTES};return true;}
bool eg_ota_progress(const eg_ota_t *o,eg_ota_progress_t *p)
{assert(o==&ota);*p=progress;return true;}
esp_err_t eg_ota_begin(eg_ota_t *o,const uint8_t *m,size_t n,uint32_t *token)
{assert(o==&ota&&m[0]==7&&n==EG_OTA_MANIFEST_BYTES&&opened==closed&&(cs.owners&(1u<<OWNER)));++begins;
 if(fault==BEGIN_QUARANTINE){*token=0;progress.state=EG_OTA_QUARANTINED;progress.cleanup_error=ESP_FAIL;return ESP_ERR_INVALID_STATE;}
 if(fault==BAD_SIG)return ESP_ERR_INVALID_CRC;
 *token=8;progress=(eg_ota_progress_t){.token=8,.image_bytes=IMAGE,.state=EG_OTA_WRITING};return ESP_OK;}
esp_err_t eg_ota_write(eg_ota_t *o,uint32_t token,uint32_t offset,const void *data,size_t len)
{assert(o==&ota&&token==8&&offset==progress.written_bytes&&len%16==0&&len<=1024&&data==scratch);
 ++writes;if(fault==WRITE_FAIL)return ESP_FAIL;
 if(fault==QUARANTINED){progress.state=EG_OTA_QUARANTINED;progress.cleanup_error=ESP_FAIL;return ESP_FAIL;}
 progress.written_bytes+=(uint32_t)len;return ESP_OK;}
esp_err_t eg_ota_finish(eg_ota_t *o,uint32_t token)
{assert(o==&ota&&token==8&&progress.written_bytes==IMAGE&&opened==closed);++finishes;
 if(fault==FINISH_FAIL){progress.state=EG_OTA_FAILED;return ESP_ERR_INVALID_CRC;}
 progress.state=EG_OTA_STAGED;return ESP_OK;}
esp_err_t eg_ota_cancel(eg_ota_t *o,uint32_t token)
{assert(o==&ota&&token==8&&(progress.state==EG_OTA_WRITING||progress.state==EG_OTA_STAGED));++cancels;progress.state=EG_OTA_CANCELLED;return ESP_OK;}

#endif
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c)
{
    assert(opened==closed&&c->transport_type==HTTP_TRANSPORT_OVER_SSL&&c->disable_auto_redirect&&
           c->cert_pem==cfg.ca&&c->cert_len==3&&!strcmp(c->if_name->ifr_name,"en0")&&c->timeout_ms==3000);
#ifdef EG_LIMIT_OTA_MAX
    extern bool test_pressure;
    assert(c->buffer_size==(test_pressure?256:512));
#endif
    if(fault==INIT_FAIL)return NULL;
    http=(struct http){.cfg=*c,.number=++opened,.length=opened==1&&!image_only?EG_OTA_MANIFEST_BYTES:IMAGE};
    assert(!strcmp(c->url,opened==1&&!image_only?cfg.manifest_url:cfg.image_url));
    return &http;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t c,const char *k,const char *v)
{assert(c==&http&&!strcmp(k,"Accept-Encoding")&&!strcmp(v,"identity"));return ESP_OK;}
esp_err_t esp_http_client_open(esp_http_client_handle_t c,int n)
{assert(c==&http&&!n);return fault==BAD_TLS?ESP_FAIL:ESP_OK;}
static void hdr(char *key,char *value)
{esp_http_client_event_t e={HTTP_EVENT_ON_HEADER,http.cfg.user_data,key,value};assert(!http.cfg.event_handler(&e));}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t c)
{
    assert(c==&http);
    if(fault!=NO_LENGTH)hdr("Content-Length","148");
    if(fault==DUPLICATE)hdr("content-length","148");
    if(fault==CHUNKED)hdr("Transfer-Encoding","chunked");
    if(fault==COMPRESSED)hdr("Content-Encoding","gzip");
    if((fault==SHORT_MANIFEST&&opened==1&&!image_only)||(fault==BAD_IMAGE_SIZE&&(opened==2||image_only)))--http.length;
    return http.length;
}
int64_t esp_http_client_get_content_length(esp_http_client_handle_t c){assert(c==&http);return http.length;}
esp_http_client_transport_t esp_http_client_get_transport_type(esp_http_client_handle_t c){assert(c==&http);return HTTP_TRANSPORT_OVER_SSL;}
int esp_http_client_get_status_code(esp_http_client_handle_t c){assert(c==&http);return fault==REDIRECT?302:200;}
bool esp_http_client_is_chunked_response(esp_http_client_handle_t c){assert(c==&http);return fault==CHUNKED;}
int esp_http_client_read(esp_http_client_handle_t c,char *buf,int n)
{
    assert(c==&http&&n>0&&http.pos+(unsigned)n<=http.length);
    if(fault==READ_FAIL&&(opened==2||image_only)&&http.pos)return 0;
    if(n>73)n=73;
#ifdef EG_SERVICES_TEST
    memcpy(buf,(opened==1?manifest_data:image_data)+http.pos,(size_t)n);
    if(opened==1 && fault==BAD_SIG && http.pos+(unsigned)n==http.length)buf[n-1]^=1;
    if(opened==2 && fault==WRITE_FAIL && !http.pos)buf[n-1]^=1;
#else
    memset(buf,7,(size_t)n);
#endif
    http.pos+=(unsigned)n;
    if(fault==TIMEOUT&&(opened==2||image_only))clock_us=INT64_C(120000000);
    return n;
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t c)
{assert(c==&http);return c->pos==c->length&&!(fault==INCOMPLETE&&(opened==2||image_only));}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t c)
{assert(c==&http&&opened==closed+1);++closed;return fault==CLEANUP_FAIL?ESP_FAIL:ESP_OK;}
#ifdef EG_SERVICES_TEST
eg_network_t *service_network(void)
{
    service_image(manifest_data,image_data,IMAGE);
    kind=EG_CONN_STA;conn.initialized=true;
    net=(eg_network_t){.connections=&conn,.owner=&net,.initialized=true,.running=true};
    cs=(eg_conn_status_t){.generation=1,.state=EG_CONN_READY,.mode=EG_CONN_AUTO,.owners=1u<<OTHER};
    ns=(eg_net_status_t){.kind=EG_CONN_STA,.generation=1,.state=EG_NET_IP,.ip={.ip={1}}};
    net.slots[0]=(eg_net_slot_t){.netif=&iface,.status=ns};
    return &net;
}
void service_disconnect(void){ns.generation++;}
void service_released(void){assert(cs.owners==(1u<<OTHER) && leases==releases);}
uint32_t service_download(eg_ota_t *o)
{
    const unsigned scenarios[]={BAD_TLS,BAD_SIG,WRITE_FAIL,GOOD};
    eg_ota_https_result_t result;
    for(unsigned i=0;i<sizeof(scenarios)/sizeof(*scenarios);++i){
        fault=scenarios[i];opened=closed=0;
        esp_err_t err=eg_ota_https_download(o,&net,kind,OWNER,&cfg,scratch,&result);
        assert(opened==closed && leases==releases && cs.owners==((1u<<OTHER)|(1u<<20)));
        assert(!result.cleanup_error && (fault==GOOD ? err==ESP_OK : err!=ESP_OK));
        if(fault==BAD_TLS||fault==BAD_SIG)assert(opened==1 && !result.written_bytes);
        if(fault==WRITE_FAIL)assert(opened==2 && result.written_bytes==IMAGE && err==ESP_ERR_INVALID_CRC);
        if(fault!=GOOD)assert(eg_ota_sleep_quiescent(o));
    }
    assert(result.token && result.written_bytes==IMAGE);
    return result.token;
}
#else
static void reset(unsigned f)
{
    image_only=sink_failure=false;streamed=0;
    fault=f;opened=closed=leases=releases=writes=begins=finishes=cancels=0;clock_us=0;
    progress=(eg_ota_progress_t){0};conn=(eg_connectivity_t){0};
    net=(eg_network_t){.connections=&conn,.owner=&net,.initialized=true,.running=true};
    cs=(eg_conn_status_t){.generation=1,.state=EG_CONN_READY,.mode=EG_CONN_AUTO,.owners=1u<<OTHER};
    ns=(eg_net_status_t){.kind=(uint8_t)kind,.generation=1,.state=EG_NET_IP,.ip={.ip={1}}};
    net.slots[0]=(eg_net_slot_t){.netif=&iface,.status=ns};
}
static esp_err_t run(eg_ota_https_result_t *r)
{return eg_ota_https_download(&ota,&net,kind,OWNER,&cfg,scratch,r);}
static esp_err_t sink(void *ctx,const uint8_t *data,size_t n)
{
    assert(!ctx&&data==scratch&&n&&n<=1024&&data[0]==7);
    if(sink_failure)return ESP_FAIL;
    streamed+=(unsigned)n;return ESP_OK;
}
static void image_stream_tests(void)
{
    const unsigned errors[]={BAD_TLS,REDIRECT,BAD_IMAGE_SIZE,CHUNKED,COMPRESSED,DUPLICATE,NO_LENGTH,READ_FAIL,INCOMPLETE,LINK_LOST,ROUTE_LOST,IP_CHANGED,TIMEOUT,CLEANUP_FAIL,RELEASE_FAIL,INIT_FAIL};
    reset(GOOD);image_only=true;
    assert(!eg_ota_https_stream_image(&net,kind,OWNER,&cfg,IMAGE,scratch,sink,NULL));
    assert(streamed==IMAGE&&opened==1&&closed==1&&leases==releases&&!writes&&!begins);
    for(unsigned i=0;i<sizeof(errors)/sizeof(errors[0]);i++){
        reset(errors[i]);image_only=true;
        assert(eg_ota_https_stream_image(&net,kind,OWNER,&cfg,IMAGE,scratch,sink,NULL));
        assert(opened==closed&&leases==releases&&!writes&&!begins);
    }
    reset(GOOD);image_only=sink_failure=true;
    assert(eg_ota_https_stream_image(&net,kind,OWNER,&cfg,IMAGE,scratch,sink,NULL));
    assert(!streamed&&opened==closed&&leases==releases&&!begins);
}
int main(void)
{
    for(unsigned k=0;k<2;++k){
        kind=k?EG_CONN_ETHERNET:EG_CONN_STA;
        image_stream_tests();
        reset(GOOD);eg_ota_https_config_t borrowed=cfg;borrowed.borrow_lease=true;
        eg_ota_https_result_t br;
        assert(eg_ota_https_download(&ota,&net,kind,OWNER,&borrowed,scratch,&br)&&!opened&&!leases);
        cs.owners|=1u<<OWNER;
        assert(!eg_ota_https_download(&ota,&net,kind,OWNER,&borrowed,scratch,&br));
        assert(!leases&&!releases&&(cs.owners&(1u<<OWNER))&&br.written_bytes==IMAGE);
        reset(READ_FAIL);cs.owners|=1u<<OWNER;
        assert(eg_ota_https_download(&ota,&net,kind,OWNER,&borrowed,scratch,&br));
        assert(!leases&&!releases&&(cs.owners&(1u<<OWNER))&&opened==closed);
        reset(GOOD);cs.owners|=1u<<OWNER;uint8_t bm[EG_FIRMWARE_MANIFEST_BYTES];
        assert(!eg_ota_https_fetch_manifest(&net,kind,OWNER,&borrowed,bm)&&!leases&&!releases);
        reset(GOOD);cs.owners|=1u<<OWNER;image_only=true;
        assert(!eg_ota_https_stream_image(&net,kind,OWNER,&borrowed,IMAGE,scratch,sink,NULL)&&!leases&&!releases&&streamed==IMAGE);

#ifdef EG_LIMIT_OTA_MAX
        extern bool test_pressure;
        test_pressure=true;
        reset(GOOD);
        eg_ota_https_result_t reduced;
        assert(!run(&reduced)&&writes==9&&reduced.written_bytes==IMAGE);
        extern void test_recover(void);
        test_recover();
#endif
        for(unsigned f=GOOD;f<=BEGIN_QUARANTINE;++f){
            reset(f);eg_ota_https_result_t r;
            esp_err_t e=run(&r);
            assert(e==r.error&&opened==closed&&leases==releases&&cs.owners==(1u<<OTHER));
            if(f==GOOD){assert(!e&&r.token==8&&r.image_bytes==IMAGE&&r.written_bytes==IMAGE&&
                writes==(unsigned)((IMAGE+http.cfg.buffer_size-1)/http.cfg.buffer_size)&&begins==1&&finishes==1&&!cancels&&progress.state==EG_OTA_STAGED);}
            else {assert(e&&progress.state!=EG_OTA_STAGED);
                if(f<=COMPRESSED||f==DUPLICATE||f==NO_LENGTH||f==CLEANUP_FAIL||f==INIT_FAIL){
                    if(f!=BAD_IMAGE_SIZE)assert(!writes);
                }
                if(f==BAD_SIG||f==BEGIN_QUARANTINE)assert(opened==1&&!writes&&!r.token);
                if(f==RELEASE_FAIL)assert(finishes==1&&cancels==1&&r.cleanup_error);
                if(f==QUARANTINED||f==BEGIN_QUARANTINE)assert(r.cleanup_error&&progress.state==EG_OTA_QUARANTINED&&!cancels);
                if(f==TIMEOUT)assert(e==ESP_ERR_TIMEOUT&&!writes);
                if(f==LINK_LOST||f==ROUTE_LOST||f==IP_CHANGED)assert(!writes&&cancels==1);
            }
        }
        uint8_t manifest[EG_FIRMWARE_MANIFEST_BYTES];
        const unsigned errors[]={BAD_TLS,REDIRECT,SHORT_MANIFEST,CHUNKED,COMPRESSED,DUPLICATE,NO_LENGTH,CLEANUP_FAIL,RELEASE_FAIL,INIT_FAIL};
        reset(GOOD);
        assert(!eg_ota_https_fetch_manifest(&net,kind,OWNER,&cfg,manifest));
        assert(opened==1&&closed==1&&leases==releases&&manifest[0]==7&&!begins&&!writes);
        for(unsigned i=0;i<sizeof(errors)/sizeof(errors[0]);i++){
            reset(errors[i]);memset(manifest,9,sizeof(manifest));
            assert(eg_ota_https_fetch_manifest(&net,kind,OWNER,&cfg,manifest));
            assert(!manifest[0]&&opened==closed&&leases==releases&&!begins&&!writes);
        }
        eg_ota_https_result_t r;
        reset(GOOD);cs.owners|=1u<<OWNER;assert(run(&r)&&!leases&&!opened);
        reset(GOOD);cs.state=EG_CONN_CONNECTING;assert(run(&r)&&!leases&&!opened);
        reset(GOOD);progress.state=EG_OTA_WRITING;assert(run(&r)&&!leases&&!opened);
        reset(GOOD);eg_ota_https_config_t bad=cfg;bad.image_url="http://release.example/image";
        assert(eg_ota_https_download(&ota,&net,kind,OWNER,&bad,scratch,&r)&&!opened&&!leases);
        bad=cfg;bad.image_url="https://user:pw@host/image";
        assert(eg_ota_https_download(&ota,&net,kind,OWNER,&bad,scratch,&r)&&!opened&&!leases);
        bad=cfg;bad.ca=NULL;
        assert(eg_ota_https_download(&ota,&net,kind,OWNER,&bad,scratch,&r)&&!opened&&!leases);
    }
    puts("HTTPS OTA coordination passed");return 0;
}
#endif
