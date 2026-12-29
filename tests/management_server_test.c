#include <assert.h>
#include <string.h>
#include "eg_server.h"
#include "eg_https_exchange.h"

static eg_network_t net;
static eg_connectivity_t conn;
static eg_event_bus_t events;
static eg_server_t server;
static eg_conn_status_t cs;
static eg_net_status_t ns;
static unsigned reqs,releases,holds,unholds,starts,stops,pumps,net_pumps;
static esp_err_t req_error,release_error,hold_error,unhold_error,start_error,stop_error,net_error;
static unsigned task=1;
TaskHandle_t xTaskGetCurrentTaskHandle(void){return (void *)(uintptr_t)task;}
esp_err_t eg_conn_status(const eg_connectivity_t *c,unsigned k,eg_conn_status_t *out)
{assert(c==&conn&&k==EG_CONN_STA);*out=cs;return ESP_OK;}
esp_err_t eg_net_status(const eg_network_t *n,unsigned k,eg_net_status_t *out)
{assert(n==&net&&k==EG_CONN_STA);*out=ns;return ESP_OK;}
esp_err_t eg_conn_request(eg_connectivity_t *c,unsigned k,unsigned id)
{
    assert(c==&conn&&k==EG_CONN_STA&&id==20);++reqs;
    if(req_error)return req_error;
    cs.owners|=UINT32_C(1)<<id;return ESP_OK;
}
esp_err_t eg_conn_release(eg_connectivity_t *c,unsigned k,unsigned id)
{
    assert(c==&conn&&k==EG_CONN_STA&&id==20);++releases;
    if(release_error)return release_error;
    cs.owners&=~(UINT32_C(1)<<id);return ESP_OK;
}
esp_err_t eg_net_pump(eg_network_t *n,TickType_t ticks)
{assert(n==&net&&!ticks);++net_pumps;return net_error;}
static esp_err_t hold(void *ctx,bool acquire)
{
    assert(ctx==&server);
    if(acquire){++holds;return hold_error;}
    ++unholds;return unhold_error;
}
static esp_err_t start(eg_server_t *s,void *ctx,uint16_t port)
{
    assert(s==&server&&ctx==s&&port==443&&s->leased&&s->held==(s->hold!=NULL)&&s->ip==ns.ip.ip.addr);
    ++starts;s->handle=(void *)1;return start_error;
}
static esp_err_t stop(eg_server_t *s,void *ctx)
{
    assert(s==&server&&ctx==s&&s->leased&&s->held==(s->hold!=NULL)&&s->handle);
    ++stops;return stop_error;
}
static void pump(eg_server_t *s,void *ctx)
{assert(s==&server&&ctx==s&&s->busy&&s->active);++pumps;}
static const eg_server_backend_t backend={.start=start,.stop=stop,.pump=pump};
static void setup(void)
{
    memset(&server,0,sizeof(server));memset(&net,0,sizeof(net));memset(&conn,0,sizeof(conn));
    memset(&events,0,sizeof(events));net.initialized=true;net.connections=&conn;net.owner=(void *)1;
    conn.initialized=true;conn.events=&events;
    cs=(eg_conn_status_t){.generation=3,.owners=1,.state=EG_CONN_READY,.mode=EG_CONN_AUTO};
    ns=(eg_net_status_t){.generation=3,.kind=EG_CONN_STA,.state=EG_NET_IP,.ip={.ip={.addr=0x0101a8c0}}};
    reqs=releases=holds=unholds=starts=stops=pumps=net_pumps=0;
    req_error=release_error=hold_error=unhold_error=start_error=stop_error=net_error=0;task=1;
    assert(eg_server_init(&server,&net,&conn,20,hold,&server)==ESP_OK&&eg_server_sleep_quiescent(&server));
}
static esp_err_t begin(void){return eg_server_start(&server,EG_CONN_STA,443,&backend,&server);}
static void coordinator(void)
{
    setup();assert(eg_server_pump(&server)==ESP_OK&&!net_pumps&&eg_server_stop(&server)==ESP_OK);
    assert(eg_server_start(&server,EG_CONN_BLE,443,&backend,&server)==ESP_ERR_INVALID_ARG);
    cs.state=EG_CONN_CONNECTING;assert(begin()==ESP_ERR_INVALID_STATE&&!reqs);
    cs.state=EG_CONN_READY;ns.state=EG_NET_LINK;assert(begin()==ESP_ERR_INVALID_STATE&&!reqs);
    ns.state=EG_NET_IP;cs.owners|=1u<<20;assert(begin()==ESP_ERR_INVALID_STATE&&!reqs);
    cs.owners=1;task=2;assert(begin()==ESP_ERR_INVALID_STATE&&!reqs);task=1;
    events.dispatching=true;assert(begin()==ESP_ERR_INVALID_STATE&&!reqs);events.dispatching=false;
    assert(begin()==ESP_OK&&server.active&&server.leased&&server.held&&!eg_server_sleep_quiescent(&server));
    assert(reqs==1&&holds==1&&starts==1&&begin()==ESP_ERR_INVALID_STATE);
    assert(eg_server_pump(&server)==ESP_OK&&pumps==1&&net_pumps==1);
    ns.ip.ip.addr+=1;assert(eg_server_pump(&server)==ESP_ERR_INVALID_STATE&&!server.active);
    assert(stops==1&&releases==1&&unholds==1&&cs.owners==1&&eg_server_sleep_quiescent(&server));
    assert(eg_server_stop(&server)==ESP_OK&&stops==1);
    setup();req_error=-2;assert(begin()==-2&&!starts&&!holds&&!releases&&eg_server_sleep_quiescent(&server));
    setup();hold_error=-3;assert(begin()==-3&&!starts&&releases==1&&unholds==1&&eg_server_sleep_quiescent(&server));
    setup();start_error=-4;assert(begin()==-4&&stops==1&&releases==1&&unholds==1&&eg_server_sleep_quiescent(&server));
    setup();start_error=-4;stop_error=-5;assert(begin()==-4&&server.quarantined&&server.cleanup_error==-5);
    assert(!releases&&!unholds&&server.leased&&server.held&&!eg_server_sleep_quiescent(&server));
    assert(eg_server_stop(&server)==ESP_ERR_INVALID_STATE&&stops==1);
    setup();assert(begin()==ESP_OK);release_error=-8;assert(eg_server_stop(&server)==-8&&server.quarantined&&stops==1&&!unholds);
    setup();assert(begin()==ESP_OK);unhold_error=-9;assert(eg_server_stop(&server)==-9&&server.quarantined&&releases==1);
    setup();assert(begin()==ESP_OK);cs.generation++;ns.generation++;assert(eg_server_pump(&server)==ESP_ERR_INVALID_STATE&&stops==1);
    setup();assert(begin()==ESP_OK);net_error=-7;assert(eg_server_pump(&server)==-7&&stops==1);
    setup();memset(&server,0,sizeof(server));
    assert(eg_server_init(&server,&net,&conn,20,NULL,NULL)==ESP_OK);
    assert(begin()==ESP_OK&&!server.held&&!holds);
    assert(eg_server_stop(&server)==ESP_OK&&!unholds&&cs.owners==1&&eg_server_sleep_quiescent(&server));
}
void mbedtls_platform_zeroize(void *p,size_t n){volatile uint8_t *b=p;while(n--)*b++=0;}
static void exchange(void)
{
    eg_https_exchange_t x;uint8_t token[32]={1},frame[68]={1},out[73];size_t n=999;
    eg_https_exchange_open(&x);assert(x.accepting&&x.phase==EG_HTTPS_EMPTY);
    assert(!eg_https_exchange_offer(&x,token,frame,3));
    assert(!eg_https_exchange_offer(&x,token,frame,69));
    assert(eg_https_exchange_offer(&x,token,frame,68)&&!eg_https_exchange_offer(&x,token,frame,68));
    assert(eg_https_exchange_take(&x)&&!eg_https_exchange_take(&x));
    x.response[0]=42;eg_https_exchange_complete(&x,1);
    assert(x.phase==EG_HTTPS_DONE&&!x.token[0]&&!x.request[0]);
    assert(eg_https_exchange_collect(&x,out,&n)&&n==1&&out[0]==42&&x.phase==EG_HTTPS_EMPTY&&!x.response[0]);
    assert(eg_https_exchange_offer(&x,token,frame,4));eg_https_exchange_timeout(&x);
    assert(!eg_https_exchange_take(&x)&&!x.token[0]&&x.phase==EG_HTTPS_EMPTY);
    assert(eg_https_exchange_offer(&x,token,frame,4)&&eg_https_exchange_take(&x));
    eg_https_exchange_timeout(&x);
    assert(x.phase==EG_HTTPS_ABANDONED&&x.token[0]&&!eg_https_exchange_offer(&x,token,frame,4));
    eg_https_exchange_complete(&x,1);assert(x.phase==EG_HTTPS_EMPTY&&!x.token[0]);
    assert(eg_https_exchange_offer(&x,token,frame,4));assert(eg_https_exchange_close(&x)&&!x.accepting&&!x.token[0]);
    assert(!eg_https_exchange_offer(&x,token,frame,4)&&!eg_https_exchange_collect(&x,out,&n)&&!n);
    /* Closing a claimed request must retain the bridge until the owner finishes. */
    eg_https_exchange_open(&x);assert(eg_https_exchange_offer(&x,token,frame,4)&&eg_https_exchange_take(&x));
    assert(!eg_https_exchange_close(&x)&&!x.accepting&&x.token[0]);
    eg_https_exchange_timeout(&x);assert(!eg_https_exchange_close(&x)&&x.phase==EG_HTTPS_ABANDONED);
    eg_https_exchange_complete(&x,1);assert(!x.accepting&&x.phase==EG_HTTPS_EMPTY&&!x.token[0]);
    assert(eg_https_exchange_close(&x));
    /* A late notification or oversized result never reaches the next exchange. */
    eg_https_exchange_open(&x);eg_https_exchange_complete(&x,1);
    assert(!eg_https_exchange_collect(&x,out,&n)&&!n);
    assert(eg_https_exchange_offer(&x,token,frame,4)&&eg_https_exchange_take(&x));
    eg_https_exchange_complete(&x,sizeof(out)+1);
    assert(eg_https_exchange_collect(&x,out,&n)&&!n&&x.phase==EG_HTTPS_EMPTY);
}
int main(void){coordinator();exchange();return 0;}
