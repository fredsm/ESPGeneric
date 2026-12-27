#include "eg_wifi_native.h"
#include "esp_wifi_default.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include <string.h>

#if !CONFIG_IDF_TARGET_ESP32S3
#error "Native Wi-Fi station is currently S3 only"
#endif
#if CONFIG_ESP_WIFI_NVS_ENABLED
#error "Native Wi-Fi must use volatile SDK configuration"
#endif
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_wifi_t) <= 160, "native Wi-Fi context must remain compact");
#endif

ESP_EVENT_DEFINE_BASE(EG_WIFI_BARRIER);
enum { P_START=1, P_DISCONNECT=2, P_STOP=4, P_SCAN=8 };
#define START_MS 5000u
#define STOP_MS 2000u
#define CONNECT_MAX_MS 60000u
#define SCAN_MAX_MS 30000u

static bool owner(const eg_wifi_t *w)
{
    return w && w->initialized && w->owner==xTaskGetCurrentTaskHandle();
}
static bool mutable(const eg_wifi_t *w)
{
    return owner(w) && !w->busy && !w->connections->busy &&
           !(w->connections->events && w->connections->events->dispatching);
}
static bool leased(const eg_wifi_t *w,unsigned id,bool exclusive)
{
    eg_conn_status_t c;
    if(id>=EG_CONN_OWNER_LIMIT||eg_conn_status(w->connections,EG_CONN_STA,&c))return false;
    uint16_t bit=(uint16_t)(1u<<id);
    return (c.owners&bit) && (!exclusive||(c.owners==bit&&c.mode==EG_CONN_AUTO));
}
static int64_t deadline(uint32_t ms){return esp_timer_get_time()+(int64_t)ms*1000;}
static TickType_t remaining(int64_t end,TickType_t cap)
{
    if (!end) return cap;
    int64_t us=end-esp_timer_get_time();
    if (us<=0) return 0;
    TickType_t ticks=pdMS_TO_TICKS((uint32_t)((us+999)/1000))+1;
    return ticks<cap?ticks:cap;
}
static void wipe(void *ptr,size_t n)
{
    volatile uint8_t *p=ptr;
    while(n--) *p++=0;
}

static void handler(void *arg,esp_event_base_t base,int32_t id,void *data)
{
    eg_wifi_t *w=arg;
    bool wake=false,notify_net=false;
    eg_net_state_t state=EG_NET_DOWN;
    uint32_t token=0;
    taskENTER_CRITICAL(&w->lock);
    if (base==EG_WIFI_BARRIER) {
        w->barrier_done=true;wake=true;
    } else if (w->accepting) {
        token=w->generation;
        if (base==WIFI_EVENT) {
            switch(id) {
            case WIFI_EVENT_STA_START:
                w->pending|=P_START;w->linked=false;notify_net=true;wake=true;break;
            case WIFI_EVENT_STA_CONNECTED:
                w->linked=true;state=EG_NET_LINK;notify_net=true;wake=true;break;
            case WIFI_EVENT_STA_DISCONNECTED:
                w->linked=false;w->pending|=P_DISCONNECT;
                w->reason=data?((wifi_event_sta_disconnected_t*)data)->reason:0;
                notify_net=true;wake=true;break;
            case WIFI_EVENT_STA_STOP:
                w->linked=false;w->pending|=P_STOP;notify_net=true;wake=true;break;
            case WIFI_EVENT_SCAN_DONE:
                w->pending|=P_SCAN;
                w->scan_ok=data && ((wifi_event_sta_scan_done_t*)data)->status==0;
                wake=true;break;
            default:break;
            }
        } else if (base==IP_EVENT && w->linked) {
            if (id==IP_EVENT_STA_GOT_IP && data &&
                ((ip_event_got_ip_t*)data)->esp_netif==w->netif) {
                state=EG_NET_IP;notify_net=true;wake=true;
            } else if (id==IP_EVENT_STA_LOST_IP) {
                state=EG_NET_LINK;notify_net=true;wake=true;
            }
        }
    }
    taskEXIT_CRITICAL(&w->lock);
    if(notify_net) (void)eg_net_signal(w->network,EG_CONN_STA,token,state);
    if(wake) xTaskNotifyGive(w->owner);
}

/* Queue fence after native producers have stopped. Unregister only after
 * queued default handlers have run. A failed fence is never retried. */
static esp_err_t fence(eg_wifi_t *w)
{
    if (!w->barrier_handler || w->barrier_failed) return ESP_ERR_INVALID_STATE;
    taskENTER_CRITICAL(&w->lock);w->barrier_done=false;taskEXIT_CRITICAL(&w->lock);
    int64_t end=deadline(STOP_MS);
    esp_err_t err=esp_event_post(EG_WIFI_BARRIER,0,NULL,0,remaining(end,portMAX_DELAY));
    while(!err) {
        taskENTER_CRITICAL(&w->lock);bool done=w->barrier_done;taskEXIT_CRITICAL(&w->lock);
        if(done) return ESP_OK;
        TickType_t ticks=remaining(end,portMAX_DELAY);
        if(!ticks){err=ESP_ERR_TIMEOUT;break;}
        (void)ulTaskNotifyTake(pdTRUE,ticks);
    }
    w->barrier_failed=true;
    return err;
}

static void scan_terminal(eg_wifi_t *w,esp_err_t err,esp_err_t cleanup)
{
    w->scan.error=err;w->scan.cleanup_error=cleanup;
    w->scan.state=(err||cleanup)?EG_WIFI_SCAN_FAILED:EG_WIFI_SCAN_DONE;
    w->scan_output=NULL;w->scan_capacity=0;w->scan_deadline=0;
    if(err||cleanup) w->scan.count=0;
}
static void copy_ap(eg_wifi_ap_t *out,const wifi_ap_record_t *ap)
{
    memset(out,0,sizeof(*out));memcpy(out->ssid,ap->ssid,32);
    memcpy(out->bssid,ap->bssid,6);out->channel=ap->primary;
    out->authmode=(uint8_t)ap->authmode;out->rssi=ap->rssi;
}
static esp_err_t collect(eg_wifi_t *w,bool ok)
{
    esp_err_t err=ok?esp_wifi_scan_get_ap_num(&w->scan.total):ESP_FAIL;
    if (!err) {
        unsigned limit=w->scan.total<w->scan_capacity?w->scan.total:w->scan_capacity;
        for(unsigned i=0;i<limit;++i){
            wifi_ap_record_t ap;
            err=esp_wifi_scan_get_ap_record(&ap);
            if(err)break;
            copy_ap(&w->scan_output[i],&ap);++w->scan.count;
        }
    }
    esp_err_t clean=esp_wifi_clear_ap_list();
    if(clean)w->scan_blocked=true;
    scan_terminal(w,err,clean);
    return err?err:clean;
}

/* Stop a scan without evicting an otherwise useful connection. A failed
 * cancellation fences out further scans until provider teardown. */
static esp_err_t cancel_scan(eg_wifi_t *w,esp_err_t reason)
{
    esp_err_t err=esp_wifi_scan_stop();
    if(!err)err=fence(w);
    taskENTER_CRITICAL(&w->lock);bool done=(w->pending&P_SCAN)!=0;taskEXIT_CRITICAL(&w->lock);
    /* Some SDK revisions may deliver SCAN_DONE after stop returns. Do not
     * permit a new scan before that terminal event is confirmed. */
    if(!err&&!done)err=ESP_ERR_TIMEOUT;
    if(done&&!w->barrier_failed)err=esp_wifi_clear_ap_list();
    if(err)w->scan_blocked=true;
    else {
        taskENTER_CRITICAL(&w->lock);w->pending&=~P_SCAN;taskEXIT_CRITICAL(&w->lock);
    }
    scan_terminal(w,reason,err);
    return err;
}

static esp_err_t stop(void *ctx)
{
    eg_wifi_t *w=ctx;
    if(!owner(w))return ESP_ERR_INVALID_STATE;
    w->deadline=0;
    (void)eg_capabilities_set_ready(w->caps,EG_CAP_WIFI,false);
    if(w->scan.state==EG_WIFI_SCAN_RUNNING)(void)cancel_scan(w,ESP_ERR_INVALID_STATE);
    taskENTER_CRITICAL(&w->lock);w->accepting=false;taskEXIT_CRITICAL(&w->lock);
    /* Cancelled output is no longer borrowed even if native teardown fails. */
    if(w->scan.state==EG_WIFI_SCAN_RUNNING)scan_terminal(w,ESP_ERR_INVALID_STATE,ESP_OK);
    esp_err_t err=ESP_OK;
    if(w->start_attempted) {
        err=esp_wifi_stop();
        if(err!=ESP_OK && err!=ESP_ERR_WIFI_NOT_STARTED && err!=ESP_ERR_WIFI_NOT_INIT)goto fail;
        w->start_attempted=false;
        if(w->barrier_handler && (err=fence(w)))goto fail;
    }
    if(w->init_attempted) {
        err=esp_wifi_deinit();
        if(err!=ESP_OK && err!=ESP_ERR_WIFI_NOT_INIT)goto fail;
        w->init_attempted=false;
    }
    if(w->barrier_handler && (err=fence(w)))goto fail;
    if(w->wifi_handler) {
        err=esp_event_handler_instance_unregister(WIFI_EVENT,ESP_EVENT_ANY_ID,w->wifi_handler);
        if(err)goto fail;
        w->wifi_handler=NULL;
    }
    if(w->ip_handler) {
        err=esp_event_handler_instance_unregister(IP_EVENT,ESP_EVENT_ANY_ID,w->ip_handler);
        if(err)goto fail;
        w->ip_handler=NULL;
    }
    if(w->barrier_handler) {
        err=esp_event_handler_instance_unregister(EG_WIFI_BARRIER,0,w->barrier_handler);
        if(err)goto fail;
        w->barrier_handler=NULL;
    }
    if(w->attached) {
        err=eg_net_detach(w->network,EG_CONN_STA,w->generation);
        if(err)goto fail;
        w->attached=false;
    }
    if(w->driver_attempted) {
        err=esp_wifi_clear_default_wifi_driver_and_handlers(w->netif);
        if(err)goto fail;
        w->driver_attempted=false;
    }
    if(w->netif){esp_netif_destroy(w->netif);w->netif=NULL;}
    w->status.state=EG_WIFI_STOPPED;w->status.cleanup_error=ESP_OK;
    w->pending=0;w->linked=false;w->scan_blocked=false;
    return ESP_OK;
fail:
    w->status.state=EG_WIFI_QUARANTINED;w->status.cleanup_error=err;
    return err;
}

static esp_err_t start(void *ctx,uint32_t generation)
{
    eg_wifi_t *w=ctx;
    if(!owner(w) || w->netif || w->init_attempted || w->barrier_failed)
        return ESP_ERR_INVALID_STATE;
    w->status=(eg_wifi_status_t){.state=EG_WIFI_STARTING};
    w->scan=(eg_wifi_scan_status_t){0};
    w->generation=generation;
    esp_err_t err=eg_net_start(w->network);
    if(err)goto failed;
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable=0;
    w->init_attempted=true;
    if((err=esp_wifi_init(&cfg)))goto failed;
    if((err=esp_wifi_set_storage(WIFI_STORAGE_RAM)))goto failed;
    if((err=esp_wifi_set_mode(WIFI_MODE_STA)))goto failed;
    esp_netif_config_t nc=ESP_NETIF_DEFAULT_WIFI_STA();
    w->netif=esp_netif_new(&nc);
    if(!w->netif){err=ESP_ERR_NO_MEM;goto failed;}
    eg_net_config_t ip={.mode=EG_NET_DHCP};
    if((err=eg_net_attach(w->network,EG_CONN_STA,generation,w->netif,&ip)))goto failed;
    w->attached=true;
    w->driver_attempted=true;
    if((err=esp_netif_attach_wifi_station(w->netif)))goto failed;
    if((err=esp_wifi_set_default_wifi_sta_handlers()))goto failed;
    if((err=esp_event_handler_instance_register(EG_WIFI_BARRIER,0,handler,w,&w->barrier_handler)))goto failed;
    if((err=esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,handler,w,&w->wifi_handler)))goto failed;
    if((err=esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,handler,w,&w->ip_handler)))goto failed;
    taskENTER_CRITICAL(&w->lock);w->accepting=true;taskEXIT_CRITICAL(&w->lock);
    w->start_attempted=true;w->deadline=deadline(START_MS);
    if((err=esp_wifi_start()))goto failed;
    return ESP_OK;
failed:
    w->status.error=err;
    return err; /* central manager invokes stop for partial rollback */
}
static const eg_conn_ops_t ops={.start=start,.stop=stop};

const eg_conn_provider_t *eg_wifi_provider(eg_wifi_t *w,eg_connectivity_t *c,
                                          eg_network_t *n,eg_capabilities_t *caps)
{
    if(!w||!c||!n||!caps||w->initialized||!(caps->board&EG_CAP_WIFI)||
       !(caps->compiled&EG_CAP_WIFI))return NULL;
    *w=(eg_wifi_t){.provider={.ops=&ops,.context=w,.kind=EG_CONN_STA,
        .coexist=EG_CONN_MASK&~(EG_CONN_BIT(EG_CONN_STA)|EG_CONN_BIT(EG_CONN_AP))},
        .connections=c,.network=n,.caps=caps,.owner=xTaskGetCurrentTaskHandle(),
        .lock=portMUX_INITIALIZER_UNLOCKED,.status={.state=EG_WIFI_STOPPED},.initialized=true};
    return &w->provider;
}

esp_err_t eg_wifi_connect(eg_wifi_t *w,unsigned id,const uint8_t *ssid,size_t len,
                          const char *password,size_t pass_len,
                          eg_wifi_security_t sec,uint32_t timeout)
{
    if(!ssid||!len||len>32||(unsigned)sec>EG_WIFI_WPA3||!timeout||timeout>CONNECT_MAX_MS||
       (sec==EG_WIFI_OPEN?pass_len!=0:(!password||pass_len<8||pass_len>63)))
        return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<len;++i)if(!ssid[i])return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<pass_len;++i)if((unsigned char)password[i]<32||(unsigned char)password[i]>126)
        return ESP_ERR_INVALID_ARG;
    if(!mutable(w)||!leased(w,id,false)||w->status.state!=EG_WIFI_IDLE||w->scan.state==EG_WIFI_SCAN_RUNNING||w->scan_blocked)
        return ESP_ERR_INVALID_STATE;
    wifi_config_t cfg={0};memcpy(cfg.sta.ssid,ssid,len);
    if(pass_len)memcpy(cfg.sta.password,password,pass_len);
    cfg.sta.threshold.authmode=sec==EG_WIFI_WPA3?WIFI_AUTH_WPA3_PSK:
        sec==EG_WIFI_WPA2?WIFI_AUTH_WPA2_PSK:WIFI_AUTH_OPEN;
    cfg.sta.threshold.rssi=-127;
    cfg.sta.pmf_cfg.capable=true;cfg.sta.pmf_cfg.required=sec==EG_WIFI_WPA3;
    cfg.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
    w->busy=true;
    esp_err_t err=esp_wifi_set_config(WIFI_IF_STA,&cfg);
    wipe(&cfg,sizeof(cfg));
    if(!err){
        w->status=(eg_wifi_status_t){.state=EG_WIFI_CONNECTING};
        w->deadline=deadline(timeout);
        err=esp_wifi_connect();
        if(err){w->status.state=EG_WIFI_IDLE;w->deadline=0;}
    }
    w->status.error=err;w->busy=false;
    return err;
}

esp_err_t eg_wifi_disconnect(eg_wifi_t *w,unsigned id)
{
    if(!mutable(w) || !leased(w,id,true) || (w->status.state!=EG_WIFI_CONNECTING&&w->status.state!=EG_WIFI_ONLINE) ||
       w->scan.state==EG_WIFI_SCAN_RUNNING || w->scan_blocked)return ESP_ERR_INVALID_STATE;
    esp_err_t err=esp_wifi_disconnect();
    if(!err){
        w->status.state=EG_WIFI_DISCONNECTING;w->deadline=deadline(START_MS);
        (void)eg_capabilities_set_ready(w->caps,EG_CAP_WIFI,false);
    }
    w->status.error=err;
    return err;
}

esp_err_t eg_wifi_scan_begin(eg_wifi_t *w,unsigned id,eg_wifi_ap_t *out,size_t capacity,uint32_t timeout)
{
    if(!out||!capacity||capacity>EG_WIFI_SCAN_LIMIT||!timeout||timeout>SCAN_MAX_MS)
        return ESP_ERR_INVALID_ARG;
    if(!mutable(w)||!leased(w,id,false)||(w->status.state!=EG_WIFI_IDLE&&w->status.state!=EG_WIFI_ONLINE)||
       w->scan.state==EG_WIFI_SCAN_RUNNING||w->scan_blocked)return ESP_ERR_INVALID_STATE;
    wifi_scan_config_t cfg={.scan_type=WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active={.min=30,.max=120}};
    w->scan=(eg_wifi_scan_status_t){.state=EG_WIFI_SCAN_RUNNING};
    w->scan_output=out;w->scan_capacity=(uint8_t)capacity;w->scan_owner=(uint8_t)id;w->scan_deadline=deadline(timeout);
    esp_err_t err=esp_wifi_scan_start(&cfg,false);
    if(err)scan_terminal(w,err,ESP_OK);
    return err;
}
esp_err_t eg_wifi_scan_cancel(eg_wifi_t *w,unsigned id)
{
    if(!mutable(w)||id!=w->scan_owner||w->scan.state!=EG_WIFI_SCAN_RUNNING)return ESP_ERR_INVALID_STATE;
    w->busy=true;
    esp_err_t err=cancel_scan(w,ESP_ERR_INVALID_STATE);
    w->busy=false;
    return err;
}
static esp_err_t failure(eg_wifi_t *w,esp_err_t err)
{
    w->status.error=err;w->deadline=0;
    return eg_conn_report(w->connections,EG_CONN_STA,w->generation,EG_CONN_FAILED,err);
}
esp_err_t eg_wifi_pump(eg_wifi_t *w,TickType_t wait)
{
    if(!mutable(w))return ESP_ERR_INVALID_STATE;
    TickType_t ticks=remaining(w->deadline,wait);
    ticks=remaining(w->scan_deadline,ticks);
    /* Wi-Fi-only hints also use the owner's existing task notification. */
    esp_err_t err=eg_net_pump(w->network,ticks);
    if(err)return err;
    if(w->status.state==EG_WIFI_STOPPED||w->status.state==EG_WIFI_QUARANTINED)return ESP_OK;
    taskENTER_CRITICAL(&w->lock);
    uint8_t pending=w->pending;w->pending=0;
    uint8_t reason=w->reason;bool scan_ok=w->scan_ok;
    taskEXIT_CRITICAL(&w->lock);
    if(pending&P_STOP)return failure(w,ESP_FAIL);
    if((pending&P_START)&&w->status.state==EG_WIFI_STARTING){
        w->status.state=EG_WIFI_IDLE;w->deadline=0;
    }
    if(pending&P_DISCONNECT){
        w->status.disconnect_reason=reason;
        (void)eg_capabilities_set_ready(w->caps,EG_CAP_WIFI,false);
        if(w->status.state==EG_WIFI_DISCONNECTING){
            w->status.state=EG_WIFI_IDLE;w->deadline=0;
        }else if(w->status.state==EG_WIFI_CONNECTING||w->status.state==EG_WIFI_ONLINE)
            return failure(w,ESP_FAIL);
    }
    eg_net_status_t ip;
    bool ready=!eg_net_status(w->network,EG_CONN_STA,&ip)&&ip.state==EG_NET_IP;
    if(w->status.state==EG_WIFI_CONNECTING&&ready){
        w->status.state=EG_WIFI_ONLINE;w->deadline=0;
    }else if(w->status.state==EG_WIFI_ONLINE&&!ready){
        w->status.state=EG_WIFI_CONNECTING;w->deadline=deadline(START_MS);
    }
    (void)eg_capabilities_set_ready(w->caps,EG_CAP_WIFI,w->status.state==EG_WIFI_ONLINE&&ready);
    if(w->deadline&&esp_timer_get_time()>=w->deadline)return failure(w,ESP_ERR_TIMEOUT);
    if(w->scan.state==EG_WIFI_SCAN_RUNNING&&!leased(w,w->scan_owner,false)){
        /* Output may have been released with its owner; never dereference it. */
        if(pending&P_SCAN){
            esp_err_t clean=esp_wifi_clear_ap_list();
            if(clean)w->scan_blocked=true;
            scan_terminal(w,ESP_ERR_INVALID_STATE,clean);
        }else (void)cancel_scan(w,ESP_ERR_INVALID_STATE);
        return ESP_ERR_INVALID_STATE;
    }
    if(pending&P_SCAN){
        if(w->scan.state==EG_WIFI_SCAN_RUNNING)err=collect(w,scan_ok);
        else if(w->scan_blocked)(void)esp_wifi_clear_ap_list();
    }else if(w->scan_deadline&&esp_timer_get_time()>=w->scan_deadline){
        err=cancel_scan(w,ESP_ERR_TIMEOUT);
        if(!err)err=ESP_ERR_TIMEOUT;
    }
    return err;
}
esp_err_t eg_wifi_status(const eg_wifi_t *w,eg_wifi_status_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_wifi_status_t){0};
    if(!owner(w))return ESP_ERR_INVALID_STATE;
    *out=w->status;return ESP_OK;
}
esp_err_t eg_wifi_scan_status(const eg_wifi_t *w,eg_wifi_scan_status_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_wifi_scan_status_t){0};
    if(!owner(w))return ESP_ERR_INVALID_STATE;
    *out=w->scan;return ESP_OK;
}
esp_err_t eg_wifi_ap_info(eg_wifi_t *w,eg_wifi_ap_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_wifi_ap_t){0};
    if(!mutable(w)||w->status.state!=EG_WIFI_ONLINE)return ESP_ERR_INVALID_STATE;
    wifi_ap_record_t ap;
    esp_err_t err=esp_wifi_sta_get_ap_info(&ap);
    if(!err)copy_ap(out,&ap);
    return err;
}
