#include "eg_wifi_native.h"
#include "esp_wifi_default.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include <string.h>

#ifdef EG_WIFI_HOSTED
#include "esp_hosted.h"
#ifdef EG_SDMMC_SHARED
#include "eg_sdmmc_shared.h"
#endif
#include "eg_board.h"
#if !CONFIG_IDF_TARGET_ESP32P4 || CONFIG_ESP_HOSTED_AUTO_CALL_INIT_BEFORE_APP_MAIN || CONFIG_ESP_HOSTED_HOST_TRANSPORT_RESTART_ON_FAILURE
#error "Hosted Wi-Fi requires explicit P4 transport activation without automatic restart"
#endif
_Static_assert(CONFIG_ESP_HOSTED_HOST_SDIO_SLOT == 1 && CONFIG_ESP_HOSTED_HOST_SDIO_BUS_WIDTH == 4 &&
    CONFIG_ESP_HOSTED_HOST_SDIO_PIN_CLK == 18 && CONFIG_ESP_HOSTED_HOST_SDIO_PIN_CMD == 19 &&
    CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D0 == 14 && CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D1 == 15 &&
    CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D2 == 16 && CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D3 == 17 &&
    CONFIG_ESP_HOSTED_HOST_RESET_GPIO == 54, "Hosted routing must match reserved board pins");
#elif !CONFIG_IDF_TARGET_ESP32S3
#error "Native Wi-Fi station is currently S3 only"
#endif
#if !defined(EG_WIFI_HOSTED) && CONFIG_ESP_WIFI_NVS_ENABLED
#error "Native Wi-Fi must use volatile SDK configuration"
#endif
#if UINTPTR_MAX == UINT32_MAX && !EG_WIFI_HOTSPOT && !defined(EG_WIFI_HOSTED)
_Static_assert(sizeof(eg_wifi_t) <= 176, "native Wi-Fi context must remain compact");
#endif

ESP_EVENT_DEFINE_BASE(EG_WIFI_BARRIER);
enum { RADIO_STA=1, RADIO_AP=2 };
enum { P_START=1, P_DISCONNECT=2, P_STOP=4, P_SCAN=8 };
#define START_MS 5000u
#define STOP_MS 2000u
#define CONNECT_MAX_MS 60000u
#define SCAN_MAX_MS 30000u

static bool owner(const eg_wifi_t *w)
{
    return w && w->initialized && w->owner==xTaskGetCurrentTaskHandle();
}
static bool mutable(eg_wifi_t *w)
{
#ifdef EG_WIFI_HOSTED
    if(!owner(w))return false;
#ifdef EG_SDMMC_SHARED
    if(w->hosted_attempted && !eg_sdmmc_live(1))return false;
#endif
    taskENTER_CRITICAL(&w->lock);
    bool transport_fault=w->hosted_fault;
    taskEXIT_CRITICAL(&w->lock);
    if(transport_fault)return false;
#endif
    return owner(w) && !w->busy && !w->connections->busy &&
#if EG_WIFI_HOTSPOT
           !w->radio_fault &&
#endif
           !(w->connections->events && w->connections->events->dispatching);
}
static bool leased(const eg_wifi_t *w,unsigned id,bool exclusive)
{
    eg_conn_status_t c;
    if(id>=EG_CONN_OWNER_LIMIT||eg_conn_status(w->connections,EG_CONN_STA,&c))return false;
    uint32_t bit=UINT32_C(1)<<id;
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
#ifdef EG_WIFI_HOSTED
    if(base==ESP_HOSTED_EVENT && !w->hosted_stopping &&
       (id==ESP_HOSTED_EVENT_TRANSPORT_FAILURE || (w->accepting && id==ESP_HOSTED_EVENT_TRANSPORT_DOWN))){
        w->hosted_fault=true;w->linked=false;wake=true;
        token=w->generation;notify_net=w->accepting;
    } else
#endif
    if (base==EG_WIFI_BARRIER) {
        w->barrier_done=true;wake=true;
    }
#if EG_WIFI_HOTSPOT
    else if(base==WIFI_EVENT && w->ap_accepting && (id==WIFI_EVENT_AP_START||id==WIFI_EVENT_AP_STOP)){
        w->ap_started=id==WIFI_EVENT_AP_START;
        w->ap_stopped=id==WIFI_EVENT_AP_STOP;
        wake=true;
    }
#endif
    else if (w->accepting
#ifdef EG_WIFI_HOSTED
             && !w->hosted_fault
#endif
             ) {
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
    if(done&&!w->barrier_failed){esp_err_t clean=esp_wifi_clear_ap_list();if(!err)err=clean;}
    if(err)w->scan_blocked=true;
    else {
        taskENTER_CRITICAL(&w->lock);w->pending&=~P_SCAN;taskEXIT_CRITICAL(&w->lock);
    }
    scan_terminal(w,reason,err);
    return err;
}

/* Revoke the caller buffer synchronously, even when another owner or ON
 * retains the radio. Completed scans can be drained without stopping them.
 * Uncertain scan cleanup blocks future scan/connect, not unrelated leases. */
static void revoke_scan(eg_wifi_t *w)
{
    if(w->scan.state!=EG_WIFI_SCAN_RUNNING)return;
#if EG_WIFI_HOTSPOT
    if(w->radio_fault){scan_terminal(w,ESP_ERR_INVALID_STATE,ESP_ERR_INVALID_STATE);w->scan_blocked=true;return;}
#endif
#ifdef EG_WIFI_HOSTED
    taskENTER_CRITICAL(&w->lock);bool broken=w->hosted_fault;taskEXIT_CRITICAL(&w->lock);
    if(broken){scan_terminal(w,ESP_ERR_INVALID_STATE,ESP_ERR_INVALID_STATE);w->scan_blocked=true;return;}
#endif
    taskENTER_CRITICAL(&w->lock);bool done=(w->pending&P_SCAN)!=0;taskEXIT_CRITICAL(&w->lock);
    if(!done){(void)cancel_scan(w,ESP_ERR_INVALID_STATE);return;}
    esp_err_t err=esp_wifi_clear_ap_list();
    if(err)w->scan_blocked=true;
    else {taskENTER_CRITICAL(&w->lock);w->pending&=~P_SCAN;taskEXIT_CRITICAL(&w->lock);}
    scan_terminal(w,ESP_ERR_INVALID_STATE,err);
}

static esp_err_t release(void *ctx,unsigned id)
{
    eg_wifi_t *w=ctx;
    if(!owner(w))return ESP_ERR_INVALID_STATE;
    if(w->scan_owner==id)revoke_scan(w);
    return ESP_OK;
}

/* SDK default handlers are installed before our common event handler. */
static esp_err_t register_handlers(eg_wifi_t *w)
{
    esp_err_t err;
    if(w->barrier_handler)return w->wifi_handler&&w->ip_handler?ESP_OK:ESP_ERR_INVALID_STATE;
    if((err=esp_event_handler_instance_register(EG_WIFI_BARRIER,0,handler,w,&w->barrier_handler)))return err;
    if((err=esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,handler,w,&w->wifi_handler)))return err;
    return esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,handler,w,&w->ip_handler);
}
static esp_err_t radio_prepare(eg_wifi_t *w)
{
    if(w->init_attempted)return ESP_OK;
    esp_err_t err=eg_net_start(w->network);
    if(err)return err;
#ifdef EG_WIFI_HOSTED
    if(w->hosted_attempted || w->hosted_fault)return ESP_ERR_INVALID_STATE;
    err=esp_event_handler_instance_register(ESP_HOSTED_EVENT,ESP_EVENT_ANY_ID,handler,w,&w->hosted_handler);
    if(err)return err;
#ifdef EG_SDMMC_SHARED
    if ((err=eg_sdmmc_transition(1,false))) return err;
#endif
    w->hosted_attempted=true;
    err=esp_hosted_init();
    if(!err)err=esp_hosted_connect_to_slave();
#ifdef EG_SDMMC_SHARED
    err=eg_sdmmc_complete(1,err);
#endif
    if(err){
        taskENTER_CRITICAL(&w->lock);w->hosted_fault=true;taskEXIT_CRITICAL(&w->lock);
        return err;
    }
#endif
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable=0;
    w->init_attempted=true;
    if((err=esp_wifi_init(&cfg)))return err;
    return esp_wifi_set_storage(WIFI_STORAGE_RAM);
}
static esp_err_t radio_enable(eg_wifi_t *w,uint8_t bit)
{
    uint8_t old=w->radio_modes;
    int mode=bit==RADIO_STA?WIFI_MODE_STA:
#if EG_WIFI_HOTSPOT
        WIFI_MODE_AP;
    if(old)mode=WIFI_MODE_APSTA;
#else
        WIFI_MODE_STA;
#endif
    esp_err_t err=esp_wifi_set_mode(mode);
    if(err){
#if EG_WIFI_HOTSPOT
        if(old)w->radio_fault=true;
#endif
        return err;
    }
    w->radio_modes=old|bit;
    if(old)return ESP_OK;
#if EG_WIFI_HOTSPOT
    if(bit==RADIO_AP && (err=esp_wifi_set_config(WIFI_IF_AP,w->ap_config)))return err;
#endif
    w->start_attempted=true;
    return esp_wifi_start();
}
static esp_err_t radio_disable(eg_wifi_t *w,uint8_t bit)
{
    esp_err_t err;
#if EG_WIFI_HOTSPOT
    if(w->radio_fault)return ESP_ERR_INVALID_STATE;
    if(w->radio_modes & ~bit){
        if(w->radio_modes & bit){
            err=esp_wifi_set_mode(bit==RADIO_STA?WIFI_MODE_AP:WIFI_MODE_STA);
            if(err){w->radio_fault=true;return err;}
            if((err=fence(w))) {w->radio_fault=true;return err;}
            w->radio_modes &= ~bit;
        }
        return ESP_OK;
    }
#else
    (void)bit;
#endif
    if(w->start_attempted){
        err=esp_wifi_stop();
        if(err!=ESP_OK&&err!=ESP_ERR_WIFI_NOT_STARTED&&err!=ESP_ERR_WIFI_NOT_INIT)return err;
        w->start_attempted=false;
        if(w->barrier_handler&&(err=fence(w)))return err;
    }
    if(w->init_attempted){
        err=esp_wifi_deinit();
        if(err!=ESP_OK&&err!=ESP_ERR_WIFI_NOT_INIT)return err;
        w->init_attempted=false;
    }
    if(w->barrier_handler&&(err=fence(w)))return err;
    if(w->wifi_handler){
        err=esp_event_handler_instance_unregister(WIFI_EVENT,ESP_EVENT_ANY_ID,w->wifi_handler);
        if(err)return err;
        w->wifi_handler=NULL;
    }
    if(w->ip_handler){
        err=esp_event_handler_instance_unregister(IP_EVENT,ESP_EVENT_ANY_ID,w->ip_handler);
        if(err)return err;
        w->ip_handler=NULL;
    }
    if(w->barrier_handler){
        err=esp_event_handler_instance_unregister(EG_WIFI_BARRIER,0,w->barrier_handler);
        if(err)return err;
        w->barrier_handler=NULL;
    }
    w->radio_modes=0;
    return ESP_OK;
}
static void wifi_ready(eg_wifi_t *w,bool sta)
{
#if EG_WIFI_HOTSPOT
    sta=!w->radio_fault&&(sta||((w->connections->ready & EG_CONN_BIT(EG_CONN_AP)) && w->ap_accepting));
#endif
#ifdef EG_WIFI_HOSTED
    (void)w;(void)sta; /* P4 never reports native Wi-Fi silicon readiness. */
#else
    (void)eg_capabilities_set_ready(w->caps,EG_CAP_WIFI,sta);
#endif
}

static esp_err_t stop(void *ctx)
{
    eg_wifi_t *w=ctx;
    if(!owner(w))return ESP_ERR_INVALID_STATE;
#ifdef EG_SDMMC_SHARED
    if(w->hosted_attempted && !eg_sdmmc_live(1)){
        taskENTER_CRITICAL(&w->lock);w->hosted_fault=true;taskEXIT_CRITICAL(&w->lock);
    }
#endif
    w->deadline=0;
    wifi_ready(w,false);
    revoke_scan(w);
    taskENTER_CRITICAL(&w->lock);w->accepting=false;taskEXIT_CRITICAL(&w->lock);
    esp_err_t err=ESP_OK;
    if(w->attached&&(err=eg_net_quiesce(w->network,EG_CONN_STA,w->generation)))goto fail;
#ifdef EG_WIFI_HOSTED
    taskENTER_CRITICAL(&w->lock);
    bool transport_fault=w->hosted_fault;
    w->hosted_stopping=true;
    taskEXIT_CRITICAL(&w->lock);
    if(transport_fault){err=ESP_ERR_INVALID_STATE;goto fail;}
    err=radio_disable(w,RADIO_STA);
#else
    err=radio_disable(w,RADIO_STA);
#endif
    if(err)goto fail;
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
#ifdef EG_WIFI_HOSTED
    if(w->hosted_attempted){
#ifdef EG_SDMMC_SHARED
        if((err=eg_sdmmc_transition(1,true)))goto fail;
        if((err=eg_sdmmc_complete(1,esp_hosted_deinit())))goto fail;
#else
        if((err=esp_hosted_deinit()))goto fail;
#endif
        w->hosted_attempted=false;
    }
    if(w->hosted_handler){
        if((err=esp_event_handler_instance_unregister(ESP_HOSTED_EVENT,ESP_EVENT_ANY_ID,w->hosted_handler)))goto fail;
        w->hosted_handler=NULL;
    }
    taskENTER_CRITICAL(&w->lock);w->hosted_stopping=false;taskEXIT_CRITICAL(&w->lock);
#endif
    w->status.state=EG_WIFI_STOPPED;w->status.cleanup_error=ESP_OK;
    w->pending=0;w->linked=false;w->scan_blocked=false;
    return ESP_OK;
fail:
#if EG_WIFI_HOTSPOT
    w->radio_fault=true;wifi_ready(w,false);
#endif
    w->status.state=EG_WIFI_QUARANTINED;w->status.cleanup_error=err;
    return err;
}

static esp_err_t start(void *ctx,uint32_t generation)
{
    eg_wifi_t *w=ctx;
    if(!owner(w) || w->netif || w->barrier_failed
#if EG_WIFI_HOTSPOT
        || w->radio_fault
#endif
       )
        return ESP_ERR_INVALID_STATE;
    w->status=(eg_wifi_status_t){.state=EG_WIFI_STARTING};
    w->scan=(eg_wifi_scan_status_t){0};
    w->generation=generation;
    esp_err_t err=radio_prepare(w);
    if(err)goto failed;
    esp_netif_config_t nc=ESP_NETIF_DEFAULT_WIFI_STA();
    w->netif=esp_netif_new(&nc);
    if(!w->netif){err=ESP_ERR_NO_MEM;goto failed;}
    eg_net_config_t ip={.mode=EG_NET_DHCP};
    if((err=eg_net_attach(w->network,EG_CONN_STA,generation,w->netif,w->sta_config?w->sta_config:&ip)))goto failed;
    w->attached=true;
    w->driver_attempted=true;
    if((err=esp_netif_attach_wifi_station(w->netif)))goto failed;
    if((err=esp_wifi_set_default_wifi_sta_handlers()))goto failed;
    if((err=register_handlers(w)))goto failed;
    taskENTER_CRITICAL(&w->lock);w->accepting=true;taskEXIT_CRITICAL(&w->lock);
    w->deadline=deadline(START_MS);
    if((err=radio_enable(w,RADIO_STA)))goto failed;
    return ESP_OK;
failed:
    w->status.error=err;
    return err; /* central manager invokes stop for partial rollback */
}
#if EG_WIFI_HOTSPOT
static bool station_admit(void *ctx,uint8_t proposed)
{
    eg_wifi_t *w=ctx;
    return !w->radio_fault && (!(proposed&EG_CONN_BIT(EG_CONN_AP)) ||
        (w->radio_modes&RADIO_STA) || (w->connections->ready&EG_CONN_BIT(EG_CONN_AP)));
}
#endif
static const eg_conn_ops_t ops={.start=start,.stop=stop,.release=release
#if EG_WIFI_HOTSPOT
    ,.admit=station_admit
#endif
};

const eg_conn_provider_t *eg_wifi_provider(eg_wifi_t *w,eg_connectivity_t *c,
                                          eg_network_t *n,eg_capabilities_t *caps)
{
    if(!w||!c||!n||!caps||w->initialized)return NULL;
#ifdef EG_WIFI_HOSTED
    if(!eg_board_has_companion())return NULL;
#else
    if(!(caps->board&EG_CAP_WIFI)||!(caps->compiled&EG_CAP_WIFI))return NULL;
#endif
    *w=(eg_wifi_t){.provider={.ops=&ops,.context=w,.kind=EG_CONN_STA,
        .coexist=EG_CONN_MASK&~(EG_CONN_BIT(EG_CONN_STA)
#if !EG_WIFI_HOTSPOT
            |EG_CONN_BIT(EG_CONN_AP)
#endif
        )},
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
        wifi_ready(w,false);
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
    if(!mutable(w)||!leased(w,id,false)||id!=w->scan_owner||w->scan.state!=EG_WIFI_SCAN_RUNNING)return ESP_ERR_INVALID_STATE;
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
#if EG_WIFI_HOTSPOT
static esp_err_t hotspot_stop(void *ctx)
{
    eg_wifi_t *w=ctx;
    if(!owner(w))return ESP_ERR_INVALID_STATE;
    w->ap_deadline=0;
    taskENTER_CRITICAL(&w->lock);w->ap_accepting=false;taskEXIT_CRITICAL(&w->lock);
    wifi_ready(w,w->status.state==EG_WIFI_ONLINE);
    esp_err_t err=ESP_OK;
    if(w->ap_attached&&(err=eg_net_quiesce(w->network,EG_CONN_AP,w->ap_generation)))goto fail;
    err=radio_disable(w,RADIO_AP);
    if(err)goto fail;
    if(w->ap_attached){
        err=eg_net_detach(w->network,EG_CONN_AP,w->ap_generation);
        if(err)goto fail;
        w->ap_attached=false;
    }
    if(w->ap_driver){
        err=esp_wifi_clear_default_wifi_driver_and_handlers(w->ap_netif);
        if(err)goto fail;
        w->ap_driver=false;
    }
    if(w->ap_netif){esp_netif_destroy(w->ap_netif);w->ap_netif=NULL;}
    w->ap_started=w->ap_stopped=false;
    return ESP_OK;
fail:
    w->radio_fault=true;wifi_ready(w,false);
    return err;
}
static bool hotspot_admit(void *ctx,uint8_t proposed)
{
    eg_wifi_t *w=ctx;
    (void)proposed;
    return !w->radio_fault && (w->ap_accepting || (w->ap_configuring && !w->radio_modes));
}
static esp_err_t hotspot_start(void *ctx,uint32_t generation)
{
    eg_wifi_t *w=ctx;
    if(!owner(w)||!w->ap_config||w->radio_modes||w->radio_fault||w->barrier_failed||w->ap_netif)
        return ESP_ERR_INVALID_STATE;
    w->ap_generation=generation;
    esp_err_t err=radio_prepare(w);
    if(err)return err;
    esp_netif_config_t nc=ESP_NETIF_DEFAULT_WIFI_AP();
    w->ap_netif=esp_netif_new(&nc);
    if(!w->ap_netif)return ESP_ERR_NO_MEM;
    if((err=eg_net_attach(w->network,EG_CONN_AP,generation,w->ap_netif,&w->ap_ip)))return err;
    w->ap_attached=true;w->ap_driver=true;
    if((err=esp_netif_attach_wifi_ap(w->ap_netif)))return err;
    if((err=esp_wifi_set_default_wifi_ap_handlers()))return err;
    if((err=register_handlers(w)))return err;
    taskENTER_CRITICAL(&w->lock);w->ap_accepting=true;taskEXIT_CRITICAL(&w->lock);
    w->ap_deadline=deadline(START_MS);
    return radio_enable(w,RADIO_AP);
}
static const eg_conn_ops_t ap_ops={.admit=hotspot_admit,.start=hotspot_start,.stop=hotspot_stop};
const eg_conn_provider_t *eg_wifi_hotspot_provider(eg_wifi_t *w)
{
    if(!owner(w))return NULL;
    w->ap_provider=(eg_conn_provider_t){.ops=&ap_ops,.context=w,.kind=EG_CONN_AP,
        .coexist=EG_CONN_MASK&~EG_CONN_BIT(EG_CONN_AP)};
    return &w->ap_provider;
}
esp_err_t eg_wifi_hotspot_start(eg_wifi_t *w,unsigned id,const uint8_t *ssid,size_t len,
    const char *password,size_t pass_len,uint8_t channel,uint8_t clients)
{
    if(!ssid||!len||len>32||!password||pass_len<8||pass_len>63||!channel||channel>11||!clients||clients>4)
        return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<len;++i)if(!ssid[i])return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<pass_len;++i)if((unsigned char)password[i]<32||(unsigned char)password[i]>126)return ESP_ERR_INVALID_ARG;
    if(!mutable(w)||w->radio_modes||w->radio_fault)return ESP_ERR_INVALID_STATE;
    eg_conn_status_t status;
    if(eg_conn_status(w->connections,EG_CONN_AP,&status)||status.mode!=EG_CONN_AUTO||status.owners)
        return ESP_ERR_INVALID_STATE;
    wifi_config_t cfg={0};
    memcpy(cfg.ap.ssid,ssid,len);cfg.ap.ssid_len=len;memcpy(cfg.ap.password,password,pass_len);
    cfg.ap.channel=channel;cfg.ap.max_connection=clients;cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
    cfg.ap.pmf_cfg.capable=true;
    /* 192.168.4.1/24, no default gateway or DNS advertised by our manager. */
    w->ap_ip=(eg_net_config_t){.mode=EG_NET_STATIC};
    const uint8_t ip[4]={192,168,4,1},mask[4]={255,255,255,0};
    memcpy(&w->ap_ip.ip.ip.addr,ip,4);memcpy(&w->ap_ip.ip.netmask.addr,mask,4);
    w->ap_config=&cfg;w->ap_configuring=true;
    esp_err_t err=eg_conn_request(w->connections,EG_CONN_AP,id);
    w->ap_configuring=false;w->ap_config=NULL;wipe(&cfg,sizeof(cfg));
    return err;
}
/* An uncertain shared-radio mode transition invalidates both logical
 * interfaces. Do not attempt a second native transition or restart. */
static esp_err_t shared_fault(eg_wifi_t *w)
{
    if(!w->radio_fault)return ESP_OK;
    esp_err_t err=ESP_OK;
    for(unsigned k=EG_CONN_STA;k<=EG_CONN_AP;++k){
        eg_conn_status_t c;
        if((w->connections->occupied&EG_CONN_BIT(k))&&
            !eg_conn_status(w->connections,k,&c)&&c.state!=EG_CONN_QUARANTINED){
            (void)eg_conn_report(w->connections,k,c.generation,EG_CONN_FAILED,ESP_FAIL);
            err=ESP_FAIL;
        }
    }
    return err;
}

static esp_err_t hotspot_pump(eg_wifi_t *w)
{
    if(!w->ap_accepting)return ESP_OK;
    taskENTER_CRITICAL(&w->lock);
    bool started=w->ap_started,stopped=w->ap_stopped;
    w->ap_started=false;
    taskEXIT_CRITICAL(&w->lock);
    esp_err_t err=ESP_OK;
    if(stopped)err=ESP_FAIL;
    else if(started){
        esp_netif_dhcp_status_t dhcp;
        err=esp_netif_dhcps_get_status(w->ap_netif,&dhcp);
        if(!err&&dhcp!=ESP_NETIF_DHCP_STARTED)err=esp_netif_dhcps_start(w->ap_netif);
        if(!err)(void)eg_net_signal(w->network,EG_CONN_AP,w->ap_generation,EG_NET_IP);
    }
    if(!err){
        eg_net_status_t status;
        if(!eg_net_status(w->network,EG_CONN_AP,&status)&&status.state==EG_NET_IP){
            w->ap_deadline=0;wifi_ready(w,w->status.state==EG_WIFI_ONLINE);
        }else if(w->ap_deadline&&esp_timer_get_time()>=w->ap_deadline)err=ESP_ERR_TIMEOUT;
    }
    if(err)return eg_conn_report(w->connections,EG_CONN_AP,w->ap_generation,EG_CONN_FAILED,err);
    return ESP_OK;
}
#endif
esp_err_t eg_wifi_pump(eg_wifi_t *w,TickType_t wait)
{
    if(!owner(w)||w->busy||w->connections->busy||(w->connections->events&&w->connections->events->dispatching))return ESP_ERR_INVALID_STATE;
#ifdef EG_SDMMC_SHARED
    if(w->hosted_attempted && w->status.state!=EG_WIFI_QUARANTINED && !eg_sdmmc_live(1))
        return failure(w,ESP_ERR_INVALID_STATE);
#endif
    TickType_t ticks=remaining(w->deadline,wait);
    ticks=remaining(w->scan_deadline,ticks);
#if EG_WIFI_HOTSPOT
    ticks=remaining(w->ap_deadline,ticks);
#endif
#if EG_WIFI_HOTSPOT
    esp_err_t fault=shared_fault(w);
    if(w->radio_fault)ticks=0;
#endif
    /* Wi-Fi-only hints also use the owner's existing task notification. */
    esp_err_t err=eg_net_pump(w->network,ticks);
    if(err)return err;
#if EG_WIFI_HOTSPOT
    if(w->radio_fault)return fault;
    err=hotspot_pump(w);
    if(err)return err;
#endif
    if(w->status.state==EG_WIFI_STOPPED||w->status.state==EG_WIFI_QUARANTINED)return ESP_OK;
    taskENTER_CRITICAL(&w->lock);
#ifdef EG_WIFI_HOSTED
    bool transport_fault=w->hosted_fault;
#endif
    uint8_t pending=w->pending;w->pending=0;
    uint8_t reason=w->reason;bool scan_ok=w->scan_ok;
    taskEXIT_CRITICAL(&w->lock);
#ifdef EG_WIFI_HOSTED
    if(transport_fault)return failure(w,ESP_FAIL);
#endif
    if(pending&P_STOP)return failure(w,ESP_FAIL);
    if((pending&P_START)&&w->status.state==EG_WIFI_STARTING){
        w->status.state=EG_WIFI_IDLE;w->deadline=0;
    }
    if(pending&P_DISCONNECT){
        w->status.disconnect_reason=reason;
        wifi_ready(w,false);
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
    wifi_ready(w,w->status.state==EG_WIFI_ONLINE&&ready);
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

void eg_wifi_profile_clear(eg_wifi_profile_t *p)
{
    if(p)wipe(p,sizeof(*p));
}
esp_err_t eg_wifi_profile_set(eg_wifi_profile_t *p,const uint8_t *ssid,size_t len,
    const char *password,size_t pass_len,eg_wifi_security_t sec)
{
    if(!p||!ssid||!len||len>32||(unsigned)sec>EG_WIFI_WPA3||
       (sec==EG_WIFI_OPEN?pass_len!=0:(!password||pass_len<8||pass_len>63)))return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<len;++i)if(!ssid[i])return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<pass_len;++i)if((unsigned char)password[i]<32||(unsigned char)password[i]>126)return ESP_ERR_INVALID_ARG;
    eg_wifi_profile_t next={.ssid_len=len,.password_len=pass_len,.security=sec};
    memcpy(next.ssid,ssid,len);if(pass_len)memcpy(next.password,password,pass_len);
    eg_wifi_profile_clear(p);*p=next;wipe(&next,sizeof(next));return ESP_OK;
}
esp_err_t eg_wifi_profile_connect(eg_wifi_t *w,unsigned id,const eg_wifi_profile_t *p,uint32_t timeout)
{
    if(!p)return ESP_ERR_INVALID_ARG;
    return eg_wifi_connect(w,id,p->ssid,p->ssid_len,(const char*)p->password,p->password_len,p->security,timeout);
}

esp_err_t eg_wifi_profile_request(eg_wifi_t *w,unsigned id,const eg_wifi_profile_t *p)
{
    if(!p||!p->ssid_len||p->ssid_len>32||p->network.mode>EG_NET_STATIC)return ESP_ERR_INVALID_ARG;
    if(!mutable(w)||w->netif)return ESP_ERR_INVALID_STATE;
    eg_conn_status_t status;
    if(eg_conn_status(w->connections,EG_CONN_STA,&status)||status.mode!=EG_CONN_AUTO||status.owners)
        return ESP_ERR_INVALID_STATE;
    w->sta_config=&p->network;
    esp_err_t err=eg_conn_request(w->connections,EG_CONN_STA,id);
    w->sta_config=NULL;
    return err;
}
