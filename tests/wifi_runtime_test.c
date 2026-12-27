#include <assert.h>
#include <string.h>
#include "eg_wifi_native.h"

esp_event_base_t WIFI_EVENT="wifi",IP_EVENT="ip";
extern esp_event_base_t EG_WIFI_BARRIER;
static int task;
static int64_t now;
static bool inited,started,attached,fail_init,fail_stop,fail_clear,fail_scan_stop,fail_fence;
static unsigned init_calls,stop_calls,deinit_calls,connect_calls,clear_calls,scan_left,scan_total;
static unsigned native_mode,storage_mode;
static esp_netif_t netif;
static eg_net_state_t hint;
static uint32_t generation;
static struct {esp_event_base_t base;esp_event_handler_t cb;void *ctx;} handlers[3];
static bool hint_dirty;
static void fire(esp_event_base_t b,int32_t id,void *data)
{
    if(b==WIFI_EVENT){
        if(id==WIFI_EVENT_STA_CONNECTED)netif.up=true;
        if(id==WIFI_EVENT_STA_DISCONNECTED||id==WIFI_EVENT_STA_STOP)netif.up=false;
    }
    for(unsigned i=0;i<3;++i)if(handlers[i].cb&&handlers[i].base==b)
        handlers[i].cb(handlers[i].ctx,b,id,data);
}
TaskHandle_t xTaskGetCurrentTaskHandle(void){return &task;}
void xTaskNotifyGive(TaskHandle_t t){assert(t==&task);}
uint32_t ulTaskNotifyTake(int clear,TickType_t ticks){assert(clear);now+=(int64_t)ticks*1000;return 1;}
int64_t esp_timer_get_time(void){return now;}
esp_err_t esp_event_handler_instance_register(esp_event_base_t b,int32_t id,esp_event_handler_t cb,void *ctx,esp_event_handler_instance_t *out)
{
    (void)id;
    for(unsigned i=0;i<3;++i)if(!handlers[i].cb){
        handlers[i].base=b;handlers[i].cb=cb;handlers[i].ctx=ctx;*out=&handlers[i];return ESP_OK;
    }
    return ESP_ERR_NO_MEM;
}
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t b,int32_t id,esp_event_handler_instance_t instance)
{
    (void)id;
    for(unsigned i=0;i<3;++i)if(instance==&handlers[i]&&handlers[i].base==b){
        handlers[i].cb=NULL;return ESP_OK;
    }
    return ESP_FAIL;
}
esp_err_t esp_event_post(esp_event_base_t base,int32_t id,const void *data,size_t size,TickType_t ticks)
{(void)data;(void)size;(void)ticks;if(fail_fence)return ESP_ERR_TIMEOUT;fire(base,id,NULL);return ESP_OK;}
esp_netif_t *esp_netif_new(const esp_netif_config_t *c){assert(c&&!attached);return &netif;}
void esp_netif_destroy(esp_netif_t *n){assert(n==&netif&&!attached&&!n->up);}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *n){assert(n==&netif);return ESP_OK;}
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void){return ESP_OK;}
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(void *n){assert(n==&netif);return ESP_OK;}
esp_err_t esp_wifi_init(const wifi_init_config_t *c){++init_calls;assert(!c->nvs_enable);if(fail_init)return ESP_FAIL;inited=true;return ESP_OK;}
esp_err_t esp_wifi_deinit(void){++deinit_calls;if(!inited)return ESP_ERR_WIFI_NOT_INIT;assert(!started);inited=false;scan_left=0;return ESP_OK;}
esp_err_t esp_wifi_set_storage(int s){storage_mode=s;return ESP_OK;}
esp_err_t esp_wifi_set_mode(int m){native_mode=m;return ESP_OK;}
esp_err_t esp_wifi_start(void){assert(inited);started=true;fire(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);return ESP_OK;}
esp_err_t esp_wifi_stop(void){++stop_calls;if(fail_stop)return ESP_FAIL;started=false;fire(WIFI_EVENT,WIFI_EVENT_STA_STOP,NULL);return ESP_OK;}
esp_err_t esp_wifi_set_config(int iface,wifi_config_t *c){assert(iface==WIFI_IF_STA&&c->sta.ssid[0]&&c->sta.pmf_cfg.capable);return ESP_OK;}
esp_err_t esp_wifi_connect(void){++connect_calls;return ESP_OK;}
esp_err_t esp_wifi_disconnect(void){wifi_event_sta_disconnected_t d={.reason=8};fire(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&d);return ESP_OK;}
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t *cfg,bool block){assert(!block&&cfg->scan_time.active.max==120);scan_left=scan_total=20;return ESP_OK;}
static void scan_done(void){wifi_event_sta_scan_done_t d={0};fire(WIFI_EVENT,WIFI_EVENT_SCAN_DONE,&d);}
esp_err_t esp_wifi_scan_stop(void){if(fail_scan_stop)return ESP_FAIL;scan_done();return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *n){*n=(uint16_t)scan_total;return ESP_OK;}
esp_err_t esp_wifi_scan_get_ap_record(wifi_ap_record_t *ap){assert(scan_left);--scan_left;*ap=(wifi_ap_record_t){.ssid="test",.rssi=-45,.primary=6};return ESP_OK;}
esp_err_t esp_wifi_clear_ap_list(void){++clear_calls;if(fail_clear)return ESP_FAIL;scan_left=0;return ESP_OK;}
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *ap){*ap=(wifi_ap_record_t){.ssid="test",.rssi=-51,.primary=1};return ESP_OK;}

/* Network contract fake intentionally keeps the real connection manager. */
esp_err_t eg_net_start(eg_network_t *m){assert(m);return ESP_OK;}
esp_err_t eg_net_attach(eg_network_t *m,unsigned k,uint32_t gen,esp_netif_t *n,const eg_net_config_t *cfg)
{assert(m&&k==EG_CONN_STA&&n==&netif&&cfg->mode==EG_NET_DHCP&&!attached);attached=true;generation=gen;hint=EG_NET_DOWN;return ESP_OK;}
esp_err_t eg_net_detach(eg_network_t *m,unsigned k,uint32_t gen)
{assert(m&&k==EG_CONN_STA&&generation==gen&&attached&&!netif.up);attached=false;hint=EG_NET_DOWN;return ESP_OK;}
bool eg_net_signal(eg_network_t *m,unsigned k,uint32_t gen,eg_net_state_t state)
{assert(m&&k==EG_CONN_STA&&gen==generation);hint=state;hint_dirty=true;return true;}
esp_err_t eg_net_pump(eg_network_t *m,TickType_t ticks)
{
    (void)ticks;
    if(attached&&hint_dirty){
        hint_dirty=false;return eg_conn_report(m->connections,EG_CONN_STA,generation,
            hint==EG_NET_IP?EG_CONN_READY:hint==EG_NET_LINK?EG_CONN_LINK_UP:EG_CONN_CONNECTING,ESP_OK);
    }
    return ESP_OK;
}
esp_err_t eg_net_status(const eg_network_t *m,unsigned k,eg_net_status_t *out)
{assert(m&&k==EG_CONN_STA);*out=(eg_net_status_t){.state=hint};return attached?ESP_OK:ESP_ERR_NOT_FOUND;}

static void setup(eg_wifi_t *w,eg_connectivity_t *c,eg_network_t *n,eg_capabilities_t *caps)
{
    *w=(eg_wifi_t){0};*c=(eg_connectivity_t){0};*n=(eg_network_t){.connections=c};
    memset(handlers,0,sizeof(handlers));netif=(esp_netif_t){0};now=0;
    inited=started=attached=fail_init=fail_stop=fail_clear=fail_scan_stop=fail_fence=hint_dirty=false;
    init_calls=stop_calls=deinit_calls=connect_calls=clear_calls=scan_left=scan_total=0;
    assert(eg_capabilities_init(caps,EG_CAP_WIFI,EG_CAP_WIFI,EG_CAP_WIFI|EG_CAP_CONNECTIVITY|EG_CAP_NETWORK));
    const eg_conn_provider_t *p=eg_wifi_provider(w,c,n,caps);
    assert(p&&!eg_conn_init(c,p,1,EG_CONN_BIT(EG_CONN_STA),caps,NULL));
    assert(!init_calls&&!caps->ready);
}
static void activate(eg_wifi_t *w,eg_connectivity_t *c)
{
    assert(!eg_conn_set_mode(c,EG_CONN_STA,EG_CONN_AUTO));
    assert(!eg_conn_request(c,EG_CONN_STA,1));
    assert(init_calls==1&&storage_mode==WIFI_STORAGE_RAM&&native_mode==WIFI_MODE_STA&&!connect_calls);
    assert(!eg_wifi_pump(w,0)&&w->status.state==EG_WIFI_IDLE);
}
static void connect(eg_wifi_t *w)
{
    assert(eg_wifi_connect(w,1,(const uint8_t*)"test",4,"short",5,EG_WIFI_WPA2,1000)==ESP_ERR_INVALID_ARG);
    assert(!eg_wifi_connect(w,1,(const uint8_t*)"test",4,"password",8,EG_WIFI_WPA2,1000));
    fire(WIFI_EVENT,WIFI_EVENT_STA_CONNECTED,NULL);
    ip_event_got_ip_t got={.esp_netif=&netif};fire(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
    assert(!eg_wifi_pump(w,0)&&w->status.state==EG_WIFI_ONLINE);
}
static void normal(void)
{
    eg_wifi_t w;eg_connectivity_t c;eg_network_t n;eg_capabilities_t caps;setup(&w,&c,&n,&caps);
    activate(&w,&c);
    eg_wifi_ap_t ap[EG_WIFI_SCAN_LIMIT];
    assert(eg_wifi_scan_begin(&w,2,ap,16,1000)==ESP_ERR_INVALID_STATE);
    assert(!eg_wifi_scan_begin(&w,1,ap,16,1000));scan_done();
    assert(!eg_wifi_pump(&w,0)&&w.scan.count==16&&w.scan.total==20&&!scan_left&&clear_calls==1);
    assert(ap[0].rssi==-45&&!w.scan_output);
    assert(!eg_wifi_scan_begin(&w,1,ap,1,1000));
    assert(!eg_wifi_scan_cancel(&w,1)&&w.scan.state==EG_WIFI_SCAN_FAILED&&!scan_left);
    connect(&w);assert(caps.ready&EG_CAP_WIFI);
    eg_wifi_ap_t info;assert(!eg_wifi_ap_info(&w,&info)&&info.rssi==-51);
    assert(!eg_conn_request(&c,EG_CONN_STA,2));
    assert(eg_wifi_disconnect(&w,1)==ESP_ERR_INVALID_STATE);
    assert(!eg_wifi_scan_begin(&w,1,ap,1,1000));
    assert(!eg_conn_release(&c,EG_CONN_STA,1));scan_done();
    assert(eg_wifi_pump(&w,0)==ESP_ERR_INVALID_STATE&&!w.scan_output&&!scan_left);
    assert(started&&w.status.state==EG_WIFI_ONLINE);
    assert(!eg_wifi_disconnect(&w,2)&&!eg_wifi_pump(&w,0)&&w.status.state==EG_WIFI_IDLE);
    assert(!eg_conn_release(&c,EG_CONN_STA,2)&&!inited&&!attached&&!caps.ready&&deinit_calls==1);
}
static void failures(void)
{
    eg_wifi_t w;eg_connectivity_t c;eg_network_t n;eg_capabilities_t caps;setup(&w,&c,&n,&caps);
    fail_init=true;assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_AUTO));
    assert(eg_conn_request(&c,EG_CONN_STA,1)==ESP_FAIL&&!attached&&!inited);
    fail_init=false;assert(!eg_conn_request(&c,EG_CONN_STA,1));assert(!eg_wifi_pump(&w,0));
    assert(!eg_wifi_connect(&w,1,(const uint8_t*)"test",4,"password",8,EG_WIFI_WPA2,1));
    now+=2000;
    assert(eg_wifi_pump(&w,0)==ESP_ERR_TIMEOUT&&!attached&&!started);
    assert(!eg_conn_request(&c,EG_CONN_STA,1));assert(!eg_wifi_pump(&w,0));
    eg_wifi_ap_t ap[1];assert(!eg_wifi_scan_begin(&w,1,ap,1,1));now+=2000;
    assert(eg_wifi_pump(&w,0)==ESP_ERR_TIMEOUT&&w.scan.error==ESP_ERR_TIMEOUT&&!scan_left&&started);
    fail_stop=true;assert(eg_conn_release(&c,EG_CONN_STA,1)==ESP_FAIL);
    assert(w.status.state==EG_WIFI_QUARANTINED&&attached&&!(caps.ready&EG_CAP_WIFI));
    assert(eg_conn_shutdown(&c)==ESP_FAIL);
}
int main(void){normal();failures();return 0;}
