#include <assert.h>
#include <string.h>
#include "eg_wifi_native.h"

esp_event_base_t WIFI_EVENT="wifi",IP_EVENT="ip";
extern esp_event_base_t EG_WIFI_BARRIER;
static int task;
static int64_t now;
static bool inited,started,attached,fail_init,fail_stop,fail_clear,fail_scan_stop,fail_fence,fail_mode;
static unsigned init_calls,stop_calls,deinit_calls,connect_calls,clear_calls,scan_left,scan_total;
static unsigned native_mode,storage_mode;
static esp_netif_t netif;
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
static esp_netif_t apif;
static bool ap_attached,ap_dirty;
static uint32_t ap_gen;
static eg_net_state_t ap_hint;
#endif
static eg_net_state_t hint;
static uint32_t generation;
static struct {esp_event_base_t base;esp_event_handler_t cb;void *ctx;} handlers[4];
#ifdef EG_WIFI_HOSTED
#include "esp_hosted.h"
#include "eg_board.h"
const char *const ESP_HOSTED_EVENT="hosted";
static bool hosted_up,fail_hosted;
bool eg_board_has_companion(void){return true;}
#ifdef EG_SDMMC_SHARED
#include "driver/sdmmc_host.h"
#include <pthread.h>
#include <stdatomic.h>
static pthread_t worker;
static atomic_bool running;
static atomic_uint transfers;
int transfer(int slot)
{
    sdmmc_command_t cmd={0};
    return sdmmc_host_do_transaction(slot,&cmd);
}
static void *traffic(void *unused)
{
    (void)unused;
    while(atomic_load(&running)){
        assert(!transfer(1));
        atomic_fetch_add(&transfers,1);
    }
    return NULL;
}
void traffic_start(void)
{
    atomic_store(&running,true);
    assert(!pthread_create(&worker,NULL,traffic,NULL));
    while(atomic_load(&transfers)<10) {}
}
void traffic_stop(void)
{
    unsigned previous=atomic_load(&transfers);
    while(atomic_load(&transfers)==previous) {}
    atomic_store(&running,false);
    assert(!pthread_join(worker,NULL));
    assert(atomic_load(&transfers)>10);
}
void check_guards(void)
{
    sdmmc_slot_config_t cfg={.width=4};
    assert(sdmmc_host_deinit_slot(0)==ESP_ERR_INVALID_STATE);
    assert(sdmmc_host_init_slot(1,&cfg)==ESP_ERR_INVALID_STATE);
}
extern esp_err_t sdmmc_host_deinit(void);
static bool global_stop, fail_deinit;
int esp_hosted_init(void){
    assert(!hosted_up);
    sdmmc_slot_config_t cfg={.width=4};
    assert(!sdmmc_host_init());
    int err=sdmmc_host_init_slot(1,&cfg);
    hosted_up=!err;
    return err;
}
int esp_hosted_deinit(void){
    assert(hosted_up && !started && !attached && !inited);
    if(fail_deinit)return ESP_FAIL;
    int err=global_stop?sdmmc_host_deinit():sdmmc_host_deinit_slot(1);
    /* Hosted 3.1.0 ignores the SDIO slot teardown result. */
    hosted_up=false;
    return global_stop ? err : ESP_OK;
}
#else
int esp_hosted_init(void){assert(!hosted_up);hosted_up=true;return ESP_OK;}
int esp_hosted_deinit(void){assert(hosted_up);hosted_up=false;return ESP_OK;}
#endif
int esp_hosted_connect_to_slave(void){assert(hosted_up);return fail_hosted?ESP_FAIL:ESP_OK;}
#endif
static bool hint_dirty;
static void fire(esp_event_base_t b,int32_t id,void *data)
{
    if(b==WIFI_EVENT){
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
        if(id==WIFI_EVENT_AP_START)apif.up=true;
        if(id==WIFI_EVENT_AP_STOP)apif.up=false;
#endif
        if(id==WIFI_EVENT_STA_CONNECTED)netif.up=true;
        if(id==WIFI_EVENT_STA_DISCONNECTED||id==WIFI_EVENT_STA_STOP)netif.up=false;
    }
    for(unsigned i=0;i<4;++i)if(handlers[i].cb&&handlers[i].base==b)
        handlers[i].cb(handlers[i].ctx,b,id,data);
}
TaskHandle_t xTaskGetCurrentTaskHandle(void){return &task;}
void xTaskNotifyGive(TaskHandle_t t){assert(t==&task);}
uint32_t ulTaskNotifyTake(int clear,TickType_t ticks){assert(clear);now+=(int64_t)ticks*1000;return 1;}
int64_t esp_timer_get_time(void){return now;}
esp_err_t esp_event_handler_instance_register(esp_event_base_t b,int32_t id,esp_event_handler_t cb,void *ctx,esp_event_handler_instance_t *out)
{
    (void)id;
    for(unsigned i=0;i<4;++i)if(!handlers[i].cb){
        handlers[i].base=b;handlers[i].cb=cb;handlers[i].ctx=ctx;*out=&handlers[i];return ESP_OK;
    }
    return ESP_ERR_NO_MEM;
}
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t b,int32_t id,esp_event_handler_instance_t instance)
{
    (void)id;
    for(unsigned i=0;i<4;++i)if(instance==&handlers[i]&&handlers[i].base==b){
        handlers[i].cb=NULL;return ESP_OK;
    }
    return ESP_FAIL;
}
esp_err_t esp_event_post(esp_event_base_t base,int32_t id,const void *data,size_t size,TickType_t ticks)
{(void)data;(void)size;(void)ticks;if(fail_fence)return ESP_ERR_TIMEOUT;fire(base,id,NULL);return ESP_OK;}
esp_netif_t *esp_netif_new(const esp_netif_config_t *c){assert(c);
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(c->dummy){assert(!ap_attached);return &apif;}
#endif
assert(!attached);return &netif;}
void esp_netif_destroy(esp_netif_t *n){
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(n==&apif){assert(!ap_attached&&!n->up);return;}
#endif
assert(n==&netif&&!attached&&!n->up);}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *n){assert(n==&netif);return ESP_OK;}
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void){return ESP_OK;}
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(void *n){assert(n==&netif
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
||n==&apif
#endif
);return ESP_OK;}
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
esp_err_t esp_netif_attach_wifi_ap(esp_netif_t *n){assert(n==&apif);return ESP_OK;}
esp_err_t esp_wifi_set_default_wifi_ap_handlers(void){return ESP_OK;}
esp_err_t esp_netif_dhcps_get_status(esp_netif_t *n,esp_netif_dhcp_status_t *d){*d=n->dhcp;return ESP_OK;}
esp_err_t esp_netif_dhcps_start(esp_netif_t *n){assert(n==&apif&&n->up);n->dhcp=ESP_NETIF_DHCP_STARTED;return ESP_OK;}
#endif
esp_err_t esp_wifi_init(const wifi_init_config_t *c){++init_calls;assert(!c->nvs_enable);if(fail_init)return ESP_FAIL;inited=true;return ESP_OK;}
esp_err_t esp_wifi_deinit(void){++deinit_calls;if(!inited)return ESP_ERR_WIFI_NOT_INIT;assert(!started);inited=false;scan_left=0;return ESP_OK;}
esp_err_t esp_wifi_set_storage(int s){storage_mode=s;return ESP_OK;}
esp_err_t esp_wifi_set_mode(int m){
if(fail_mode)return ESP_FAIL;
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(started){
    if(native_mode==WIFI_MODE_AP&&m==WIFI_MODE_APSTA)fire(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
    if(native_mode==WIFI_MODE_APSTA&&m==WIFI_MODE_AP)fire(WIFI_EVENT,WIFI_EVENT_STA_STOP,NULL);
    if(native_mode==WIFI_MODE_APSTA&&m==WIFI_MODE_STA)fire(WIFI_EVENT,WIFI_EVENT_AP_STOP,NULL);
}
#endif
native_mode=m;return ESP_OK;}
esp_err_t esp_wifi_start(void){assert(inited);started=true;
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(native_mode==WIFI_MODE_AP)fire(WIFI_EVENT,WIFI_EVENT_AP_START,NULL);else
#endif
{fire(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);}
return ESP_OK;}
esp_err_t esp_wifi_stop(void){++stop_calls;if(fail_stop)return ESP_FAIL;started=false;
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(native_mode==WIFI_MODE_AP)fire(WIFI_EVENT,WIFI_EVENT_AP_STOP,NULL);else
#endif
{fire(WIFI_EVENT,WIFI_EVENT_STA_STOP,NULL);}
return ESP_OK;}
esp_err_t esp_wifi_set_config(int iface,wifi_config_t *c){
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(iface==WIFI_IF_AP){assert(!started&&c->ap.ssid_len&&c->ap.password[0]&&c->ap.max_connection<=4);return ESP_OK;}
#endif
assert(iface==WIFI_IF_STA&&c->sta.ssid[0]&&c->sta.pmf_cfg.capable);return ESP_OK;}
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
{
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(k==EG_CONN_AP){assert(n==&apif&&cfg->mode==EG_NET_STATIC&&!ap_attached);ap_attached=true;ap_gen=gen;ap_hint=EG_NET_DOWN;return ESP_OK;}
#endif
assert(m&&k==EG_CONN_STA&&n==&netif&&cfg->mode==EG_NET_DHCP&&!attached);attached=true;generation=gen;hint=EG_NET_DOWN;return ESP_OK;}
esp_err_t eg_net_quiesce(eg_network_t *m,unsigned k,uint32_t gen)
{
    eg_conn_status_t c;assert(!eg_conn_status(m->connections,k,&c)&&c.state==EG_CONN_STOPPING&&c.generation==gen);
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
    if(k==EG_CONN_AP){assert(ap_attached&&ap_gen==gen);ap_hint=EG_NET_DOWN;ap_dirty=false;return ESP_OK;}
#endif
    assert(k==EG_CONN_STA&&generation==gen&&attached);hint=EG_NET_DOWN;hint_dirty=false;return ESP_OK;
}
esp_err_t eg_net_detach(eg_network_t *m,unsigned k,uint32_t gen)
{
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(k==EG_CONN_AP){assert(ap_attached&&ap_gen==gen&&!apif.up);ap_attached=false;return ESP_OK;}
#endif
assert(m&&k==EG_CONN_STA&&generation==gen&&attached&&!netif.up);attached=false;hint=EG_NET_DOWN;return ESP_OK;}
bool eg_net_signal(eg_network_t *m,unsigned k,uint32_t gen,eg_net_state_t state)
{
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(k==EG_CONN_AP){assert(gen==ap_gen&&ap_attached);ap_hint=state;ap_dirty=true;return true;}
#endif
assert(m&&k==EG_CONN_STA&&gen==generation);hint=state;hint_dirty=true;return true;}
esp_err_t eg_net_pump(eg_network_t *m,TickType_t ticks)
{
    (void)ticks;
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
    if(ap_attached&&ap_dirty){ap_dirty=false;if(m->connections->slots[EG_CONN_AP].state!=EG_CONN_QUARANTINED)assert(!eg_conn_report(m->connections,EG_CONN_AP,ap_gen,EG_CONN_READY,ESP_OK));}
#endif
    if(attached&&hint_dirty){
        hint_dirty=false;if(m->connections->slots[EG_CONN_STA].state==EG_CONN_QUARANTINED)return ESP_OK;
        return eg_conn_report(m->connections,EG_CONN_STA,generation,
            hint==EG_NET_IP?EG_CONN_READY:hint==EG_NET_LINK?EG_CONN_LINK_UP:EG_CONN_CONNECTING,ESP_OK);
    }
    return ESP_OK;
}
esp_err_t eg_net_status(const eg_network_t *m,unsigned k,eg_net_status_t *out)
{
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
if(k==EG_CONN_AP){*out=(eg_net_status_t){.state=ap_dirty?EG_NET_DOWN:ap_hint};return ap_attached?ESP_OK:ESP_ERR_NOT_FOUND;}
#endif
assert(m&&k==EG_CONN_STA);*out=(eg_net_status_t){.state=hint};return attached?ESP_OK:ESP_ERR_NOT_FOUND;}

static void setup(eg_wifi_t *w,eg_connectivity_t *c,eg_network_t *n,eg_capabilities_t *caps)
{
    *w=(eg_wifi_t){0};*c=(eg_connectivity_t){0};*n=(eg_network_t){.connections=c};
    memset(handlers,0,sizeof(handlers));netif=(esp_netif_t){0};now=0;
#ifdef EG_WIFI_HOSTED
    hosted_up=fail_hosted=false;
#endif
    inited=started=attached=fail_init=fail_stop=fail_clear=fail_scan_stop=fail_fence=fail_mode=hint_dirty=false;
    init_calls=stop_calls=deinit_calls=connect_calls=clear_calls=scan_left=scan_total=0;
    assert(eg_capabilities_init(caps,EG_CAP_WIFI,EG_CAP_WIFI,EG_CAP_WIFI|EG_CAP_CONNECTIVITY|EG_CAP_NETWORK));
    const eg_conn_provider_t *p=eg_wifi_provider(w,c,n,caps);
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
    static eg_conn_provider_t providers[2];
    apif=(esp_netif_t){0};ap_attached=ap_dirty=false;ap_hint=EG_NET_DOWN;
    providers[0]=*p;providers[1]=*eg_wifi_hotspot_provider(w);
    assert(!eg_conn_init(c,providers,2,EG_CONN_BIT(EG_CONN_STA)|EG_CONN_BIT(EG_CONN_AP),caps,NULL));
#else
    assert(p&&!eg_conn_init(c,p,1,EG_CONN_BIT(EG_CONN_STA),caps,NULL));
#endif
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
    connect(&w);
#ifdef EG_WIFI_HOSTED
    assert(!(caps.ready&EG_CAP_WIFI)&&hosted_up);
#else
    assert(caps.ready&EG_CAP_WIFI);
#endif
    eg_wifi_ap_t info;assert(!eg_wifi_ap_info(&w,&info)&&info.rssi==-51);
    assert(!eg_wifi_disconnect(&w,1)&&!eg_wifi_pump(&w,0)&&w.status.state==EG_WIFI_IDLE);
    connect(&w);
    /* ON retains the radio even when its last client lease is released. */
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_ON));
    memset(ap,0,sizeof(ap));assert(!eg_wifi_scan_begin(&w,1,ap,1,1000));
    assert(!eg_conn_release(&c,EG_CONN_STA,1)&&started&&!w.scan_output);
    assert(!eg_conn_request(&c,EG_CONN_STA,1)&&!eg_wifi_pump(&w,0)&&!ap[0].rssi);
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_AUTO));
    assert(!eg_conn_request(&c,EG_CONN_STA,2));
    assert(eg_wifi_disconnect(&w,1)==ESP_ERR_INVALID_STATE);
    assert(!eg_wifi_scan_begin(&w,1,ap,1,1000));
    memset(ap,0,sizeof(ap));
    assert(!eg_conn_release(&c,EG_CONN_STA,1)&&!w.scan_output&&!scan_left);
    assert(!eg_conn_request(&c,EG_CONN_STA,1));
    assert(!eg_wifi_pump(&w,0)&&!ap[0].rssi);
    /* Completed native scan queued before release must be drained, not copied. */
    assert(!eg_wifi_scan_begin(&w,1,ap,1,1000));scan_done();
    assert(!eg_conn_release(&c,EG_CONN_STA,1)&&!w.scan_output&&!scan_left);
    assert(!eg_conn_request(&c,EG_CONN_STA,1));assert(!eg_wifi_pump(&w,0)&&!ap[0].rssi);
    /* Native cancellation failure still revokes output; retain existing link. */
    assert(!eg_wifi_scan_begin(&w,1,ap,1,1000));fail_scan_stop=true;
    assert(!eg_conn_release(&c,EG_CONN_STA,1)&&!w.scan_output&&w.scan_blocked);
    assert(w.scan.cleanup_error==ESP_FAIL);
    assert(!eg_conn_request(&c,EG_CONN_STA,1));
    assert(eg_wifi_scan_begin(&w,1,ap,1,1000)==ESP_ERR_INVALID_STATE);
    scan_done();assert(!eg_wifi_pump(&w,0)&&!ap[0].rssi&&!scan_left);
    assert(!eg_conn_release(&c,EG_CONN_STA,1));
    assert(started&&w.status.state==EG_WIFI_ONLINE);
    /* A blocked scan deliberately prevents disconnect until clean teardown. */
    assert(eg_wifi_disconnect(&w,2)==ESP_ERR_INVALID_STATE);
    assert(!eg_conn_release(&c,EG_CONN_STA,2)&&!inited&&!attached&&!caps.ready&&deinit_calls==1);
    fail_scan_stop=false;assert(!eg_conn_request(&c,EG_CONN_STA,2)&&!eg_wifi_pump(&w,0));
    assert(!w.scan_blocked);
    assert(!eg_conn_release(&c,EG_CONN_STA,2)&&!inited&&!attached&&!caps.ready&&deinit_calls==2);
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
static void profiles(void)
{
    eg_wifi_profile_t p={0};
    assert(!eg_wifi_profile_set(&p,(const uint8_t*)"test",4,"password",8,EG_WIFI_WPA2));
    assert(p.ssid_len==4&&p.password_len==8);
    assert(eg_wifi_profile_set(&p,(const uint8_t*)"test",4,"short",5,EG_WIFI_WPA2)==ESP_ERR_INVALID_ARG);
    assert(p.password_len==8);eg_wifi_profile_clear(&p);
    for(size_t i=0;i<sizeof(p);++i)assert(!((uint8_t*)&p)[i]);
}
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
static void hotspot(void)
{
    eg_wifi_t w;eg_connectivity_t c;eg_network_t n;eg_capabilities_t caps;setup(&w,&c,&n,&caps);
    assert(!eg_conn_set_mode(&c,EG_CONN_AP,EG_CONN_AUTO));
    assert(eg_wifi_hotspot_start(&w,1,(const uint8_t*)"test",4,"short",5,1,2)==ESP_ERR_INVALID_ARG);
    assert(!eg_wifi_hotspot_start(&w,1,(const uint8_t*)"test",4,"password",8,1,2));
    assert(!eg_wifi_pump(&w,0)&&!eg_wifi_pump(&w,0));
    assert(c.ready&EG_CONN_BIT(EG_CONN_AP));assert(caps.ready&EG_CAP_WIFI);
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_AUTO));
    assert(!eg_conn_request(&c,EG_CONN_STA,1));
    assert(native_mode==WIFI_MODE_APSTA&&init_calls==1);
    assert(!eg_wifi_pump(&w,0));connect(&w);
    assert(!eg_conn_release(&c,EG_CONN_AP,1)&&started&&!ap_attached&&attached);
    assert(native_mode==WIFI_MODE_STA&&stop_calls==0&&deinit_calls==0&&(caps.ready&EG_CAP_WIFI));
    assert(eg_wifi_hotspot_start(&w,1,(const uint8_t*)"test",4,"password",8,1,2)==ESP_ERR_INVALID_STATE);
    assert(!eg_conn_release(&c,EG_CONN_STA,1)&&!started&&!inited&&deinit_calls==1);
}
static void shared_mode_fault(void)
{
    eg_wifi_t w;eg_connectivity_t c;eg_network_t n;eg_capabilities_t caps;setup(&w,&c,&n,&caps);
    assert(!eg_conn_set_mode(&c,EG_CONN_AP,EG_CONN_AUTO));
    assert(!eg_wifi_hotspot_start(&w,1,(const uint8_t*)"test",4,"password",8,1,2));
    assert(!eg_wifi_pump(&w,0)&&!eg_wifi_pump(&w,0));
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_AUTO));
    assert(!eg_conn_request(&c,EG_CONN_STA,1)&&!eg_wifi_pump(&w,0));connect(&w);
    fail_mode=true;assert(eg_conn_release(&c,EG_CONN_AP,1)==ESP_FAIL);
    assert(!(caps.ready&EG_CAP_WIFI)&&c.slots[EG_CONN_AP].state==EG_CONN_QUARANTINED);
    assert(eg_wifi_pump(&w,0)==ESP_FAIL);
    assert(c.slots[EG_CONN_STA].state==EG_CONN_QUARANTINED&&!c.ready&&!caps.ready);
    assert(started&&!deinit_calls&&!stop_calls&&eg_conn_shutdown(&c)==ESP_ERR_INVALID_STATE);
}
#endif
#ifdef EG_WIFI_HOSTED
static void hosted_failures(void)
{
    eg_wifi_t w;eg_connectivity_t c;eg_network_t n;eg_capabilities_t caps;
    setup(&w,&c,&n,&caps);assert(!hosted_up);activate(&w,&c);
    connect(&w);fire(ESP_HOSTED_EVENT,ESP_HOSTED_EVENT_TRANSPORT_FAILURE,NULL);
    assert(eg_wifi_pump(&w,0)!=ESP_OK && w.status.state==EG_WIFI_QUARANTINED);
    assert(!c.ready && hosted_up);
    setup(&w,&c,&n,&caps);fail_hosted=true;
    assert(!eg_conn_set_mode(&c,EG_CONN_STA,EG_CONN_AUTO));
    assert(eg_conn_request(&c,EG_CONN_STA,1)!=ESP_OK);
    assert(w.status.state==EG_WIFI_QUARANTINED&&init_calls==0);
}
#endif
#ifdef EG_SDMMC_SHARED
static eg_wifi_t radio;
static eg_connectivity_t conn;
static eg_network_t network;
static eg_capabilities_t capabilities;
void peer_setup(void)
{
    setup(&radio,&conn,&network,&capabilities);
    assert(!eg_conn_set_mode(&conn,EG_CONN_STA,EG_CONN_AUTO));
}
int peer_start(bool fail_wifi)
{
    fail_init=fail_wifi;
    int err=eg_conn_request(&conn,EG_CONN_STA,1);
    if(!err){
        assert(!eg_wifi_pump(&radio,0));
        connect(&radio);
    }
    return err;
}
void peer_check(void)
{
    eg_wifi_ap_t info;
    assert(!transfer(1));
    assert(hosted_up && started && attached && radio.status.state==EG_WIFI_ONLINE);
    assert(!eg_wifi_ap_info(&radio,&info) && info.rssi==-51);
}
void peer_fault(void)
{
    fire(ESP_HOSTED_EVENT,ESP_HOSTED_EVENT_TRANSPORT_FAILURE,NULL);
    assert(eg_wifi_pump(&radio,0)!=ESP_OK && radio.status.state==EG_WIFI_QUARANTINED);
    assert(!conn.ready && hosted_up);
}
void peer_blocked(void)
{
    eg_wifi_ap_t info;
    assert(eg_wifi_ap_info(&radio,&info)==ESP_ERR_INVALID_STATE);
    assert(eg_wifi_pump(&radio,0)!=ESP_OK && radio.status.state==EG_WIFI_QUARANTINED);
    assert(!conn.ready);
}
int peer_stop(bool global,bool fail)
{
    global_stop=global; fail_deinit=fail;
    return eg_conn_release(&conn,EG_CONN_STA,1);
}
int standalone_wifi_test(void)
#else
int main(void)
#endif
{normal();failures();profiles();
#ifdef EG_WIFI_HOSTED
hosted_failures();
#endif
#if CONFIG_ESP_WIFI_SOFTAP_SUPPORT
hotspot();shared_mode_fault();
#endif
return 0;}
