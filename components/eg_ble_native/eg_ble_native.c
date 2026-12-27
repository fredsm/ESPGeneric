#include "eg_ble_native.h"
#include "sdkconfig.h"
#include "esp_timer.h"
#include "nimble/nimble_port.h"
#include "host/ble_hs.h"
#include "host/ble_hs_id.h"
#include "host/ble_hs_stop.h"
#include <string.h>

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_ENABLED || !CONFIG_BT_CONTROLLER_ENABLED
#error "Native BLE requires S3 NimBLE controller and host"
#endif
#if CONFIG_BT_BLUEDROID_ENABLED || CONFIG_BT_NIMBLE_ROLE_CENTRAL || CONFIG_BT_NIMBLE_ROLE_PERIPHERAL || CONFIG_BT_NIMBLE_NVS_PERSIST
#error "This provider is observer/broadcaster only, with no persistent bonds"
#endif
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ble_t)<=320, "BLE adapter memory must remain bounded");
#endif
#define START_MS 5000u
#define STOP_MS 3000u
#define MAX_MS 30000u
static eg_ble_t *active;
static struct ble_hs_stop_listener stop_listener;
static struct ble_npl_event exit_event;

static bool owner(const eg_ble_t *b)
{ return b&&b->initialized&&b->owner==xTaskGetCurrentTaskHandle(); }
static bool mutable(eg_ble_t *b)
{ return owner(b)&&b->connections->running&&!b->connections->busy&&
    !(b->connections->events&&b->connections->events->dispatching); }
static bool leased(const eg_ble_t *b,unsigned id)
{
    eg_conn_status_t c;
    return id<EG_CONN_OWNER_LIMIT&&!eg_conn_status(b->connections,EG_CONN_BLE,&c)&&
           (c.owners&(1u<<id));
}
static int64_t deadline(uint32_t ms){return esp_timer_get_time()+(int64_t)ms*1000;}
static TickType_t remaining(int64_t end,TickType_t cap)
{
    if(!end)return cap;
    int64_t delta=end-esp_timer_get_time();
    if(delta<=0)return 0;
    TickType_t ticks=pdMS_TO_TICKS((uint32_t)((delta+999)/1000))+1;
    return ticks<cap?ticks:cap;
}
static void increment(uint16_t *v){if(*v<UINT16_MAX)++*v;}
static void wake(eg_ble_t *b){xTaskNotifyGive(b->owner);}
static void sync_cb(void)
{
    eg_ble_t *b=active;
    if(!b)return;
    taskENTER_CRITICAL(&b->lock);bool allowed=b->accepting&&!b->fault;taskEXIT_CRITICAL(&b->lock);
    if(!allowed)return;
    /* A fresh non-resolvable private address for each host activation. */
    ble_addr_t addr;
    int rc=ble_hs_id_gen_rnd(1,&addr);
    if(!rc)rc=ble_hs_id_set_rnd(addr.val);
    taskENTER_CRITICAL(&b->lock);
    if(b->accepting&&!b->fault){
        b->synced=rc==0;
        if(rc){b->fault=true;b->status.native_error=rc;}
    }
    taskEXIT_CRITICAL(&b->lock);wake(b);
}
static void reset_cb(int reason)
{
    eg_ble_t *b=active;if(!b)return;
    taskENTER_CRITICAL(&b->lock);
    if(b->accepting){b->fault=true;b->synced=false;b->status.native_error=reason;}
    taskEXIT_CRITICAL(&b->lock);wake(b);
}
static int gap_event(struct ble_gap_event *event,void *arg)
{
    eg_ble_t *b=active;if(!b)return 0;
    bool notify=false;
    taskENTER_CRITICAL(&b->lock);
    if(b->accepting&&!b->fault&&b->token==(uint32_t)(uintptr_t)arg&&b->token){
        if(event->type==BLE_GAP_EVENT_DISC&&b->status.operation==EG_BLE_SCAN&&!b->finished){
            increment(&b->status.seen);
            if(b->count==EG_BLE_MAILBOX_LIMIT)increment(&b->status.dropped);
            else {
                const struct ble_gap_disc_desc *d=&event->disc;
                eg_ble_report_t *r=&b->mailbox[(b->head+b->count)%EG_BLE_MAILBOX_LIMIT];
                *r=(eg_ble_report_t){.address_type=d->addr.type,.event_type=d->event_type,.rssi=d->rssi};
                memcpy(r->address,d->addr.val,sizeof(r->address));
                r->length=d->length_data>EG_BLE_ADV_LIMIT?EG_BLE_ADV_LIMIT:d->length_data;
                if(r->length&&d->data)memcpy(r->data,d->data,r->length);else r->length=0;
                ++b->count;
            }
            notify=true;
        }else if((event->type==BLE_GAP_EVENT_DISC_COMPLETE&&b->status.operation==EG_BLE_SCAN)||
                 (event->type==BLE_GAP_EVENT_ADV_COMPLETE&&b->status.operation==EG_BLE_ADVERTISE)){
            b->status.native_error=event->type==BLE_GAP_EVENT_DISC_COMPLETE?
                event->disc_complete.reason:event->adv_complete.reason;
            b->finished=true;notify=true;
        }
    }
    taskEXIT_CRITICAL(&b->lock);if(notify)wake(b);
    return 0;
}

/* Use the public NimBLE event queue in its one host worker. Unlike
 * nimble_port_stop(), the owner can time out waiting for stop/exit signals.
 * The SDK's individual HCI operations retain their own blocking semantics. */
static void exit_cb(struct ble_npl_event *ev){(void)ev;}
static void host_task(void *arg)
{
    eg_ble_t *b=arg;
    struct ble_npl_eventq *q=nimble_port_get_dflt_eventq();
    for(;;){
        struct ble_npl_event *ev=ble_npl_eventq_get(q,BLE_NPL_TIME_FOREVER);
        if(ev==&exit_event)break;
        if(ev)ble_npl_event_run(ev);
    }
    TaskHandle_t notify=b->owner;
    taskENTER_CRITICAL(&b->lock);b->exited=true;taskEXIT_CRITICAL(&b->lock);
    /* After exited the worker never touches the host or provider again. */
    xTaskNotifyGive(notify);vTaskDelete(NULL);
}
static void stopped(int rc,void *arg)
{
    eg_ble_t *b=arg;
    taskENTER_CRITICAL(&b->lock);b->stop_result=rc;b->stop_done=true;taskEXIT_CRITICAL(&b->lock);
    wake(b);
}
static bool wait_flag(eg_ble_t *b,bool exit)
{
    int64_t end=deadline(STOP_MS);
    for(;;){
        taskENTER_CRITICAL(&b->lock);bool done=exit?b->exited:b->stop_done;taskEXIT_CRITICAL(&b->lock);
        if(done)return true;
        TickType_t t=remaining(end,portMAX_DELAY);if(!t)return false;
        (void)ulTaskNotifyTake(pdTRUE,t);
    }
}
/* Owner invalidates callback token first, before native cancellation. */
static uint8_t close_op(eg_ble_t *b,esp_err_t reason)
{
    taskENTER_CRITICAL(&b->lock);
    uint8_t op=b->status.operation;
    b->token=0;b->status.operation=EG_BLE_NONE;b->finished=false;
    while(b->count){increment(&b->status.dropped);--b->count;}
    b->head=0;b->output=NULL;b->capacity=0;
    if(op!=EG_BLE_NONE)b->status.operation_error=reason;
    taskEXIT_CRITICAL(&b->lock);
    b->deadline=0;
    return op;
}
static int cancel_native(uint8_t op)
{
    int rc=op==EG_BLE_SCAN?ble_gap_disc_cancel():op==EG_BLE_ADVERTISE?ble_gap_adv_stop():0;
    return rc==BLE_HS_EALREADY?0:rc;
}
static esp_err_t stop(void *arg)
{
    eg_ble_t *b=arg;if(!owner(b))return ESP_ERR_INVALID_STATE;
    (void)eg_capabilities_set_ready(b->caps,EG_CAP_BLE,false);
    taskENTER_CRITICAL(&b->lock);
    b->accepting=false;bool fault=b->fault;
    taskEXIT_CRITICAL(&b->lock);
    uint8_t op=close_op(b,ESP_ERR_INVALID_STATE);
    esp_err_t err=ESP_OK;
    if(b->init_attempted&&!b->native_initialized){err=ESP_ERR_INVALID_STATE;goto fail;}
    if(b->task_started){
        if(!fault&&cancel_native(op)){err=ESP_FAIL;goto fail;}
        int rc=ble_hs_stop(&stop_listener,stopped,b);
        if(rc!=0&&rc!=BLE_HS_EALREADY){b->status.native_error=rc;err=ESP_FAIL;goto fail;}
        if(rc==0){
            if(!wait_flag(b,false)){err=ESP_ERR_TIMEOUT;goto fail;}
            if(b->stop_result){err=ESP_FAIL;goto fail;}
        }
        ble_npl_eventq_put(nimble_port_get_dflt_eventq(),&exit_event);
        if(!wait_flag(b,true)){err=ESP_ERR_TIMEOUT;goto fail;}
        b->task_started=false;
    }
    if(b->native_initialized){
        ble_npl_event_deinit(&exit_event);
        err=nimble_port_deinit();if(err)goto fail;
        b->native_initialized=false;
    }
    active=NULL;b->init_attempted=false;
    b->status.state=EG_BLE_STOPPED;b->status.cleanup_error=ESP_OK;
    return ESP_OK;
fail:
    b->status.state=EG_BLE_QUARANTINED;b->status.cleanup_error=err;
    return err;
}
static esp_err_t start(void *arg,uint32_t generation)
{
    eg_ble_t *b=arg;
    if(!owner(b)||active||b->init_attempted)return ESP_ERR_INVALID_STATE;
    b->status=(eg_ble_status_t){.state=EG_BLE_STARTING};b->generation=generation;
    b->synced=b->fault=b->finished=b->exited=b->stop_done=false;b->stop_result=0;
    b->init_attempted=true;active=b;
    esp_err_t err=nimble_port_init();
    if(err){b->status.error=err;return err;}
    b->native_initialized=true;
    ble_npl_event_init(&exit_event,exit_cb,NULL);
    memset(&stop_listener,0,sizeof(stop_listener));
    ble_hs_cfg.sync_cb=sync_cb;ble_hs_cfg.reset_cb=reset_cb;
    b->accepting=true;b->deadline=deadline(START_MS);
    if(xTaskCreatePinnedToCore(host_task,"eg_nimble",NIMBLE_HS_STACK_SIZE,b,
                             configMAX_PRIORITIES-4,NULL,NIMBLE_CORE)!=pdPASS){
        b->status.error=ESP_ERR_NO_MEM;return ESP_ERR_NO_MEM;
    }
    b->task_started=true;
    return ESP_OK;
}
static esp_err_t release(void *arg,unsigned id)
{
    eg_ble_t *b=arg;
    if(b->status.operation==EG_BLE_NONE||b->operation_owner!=id)return ESP_OK;
    uint8_t op=close_op(b,ESP_ERR_INVALID_STATE);
    int rc=cancel_native(op);
    if(!rc)return ESP_OK;
    taskENTER_CRITICAL(&b->lock);b->status.native_error=rc;b->fault=true;taskEXIT_CRITICAL(&b->lock);
    return ESP_FAIL;
}
static const eg_conn_ops_t ops={.start=start,.stop=stop,.release=release};
const eg_conn_provider_t *eg_ble_provider(eg_ble_t *b,eg_connectivity_t *c,eg_capabilities_t *caps)
{
    if(!b||!c||!caps||b->initialized||!(caps->board&EG_CAP_BLE)||!(caps->compiled&EG_CAP_BLE))return NULL;
    *b=(eg_ble_t){.provider={.ops=&ops,.context=b,.kind=EG_CONN_BLE,.coexist=EG_CONN_MASK&~EG_CONN_BIT(EG_CONN_BLE)},
        .connections=c,.caps=caps,.owner=xTaskGetCurrentTaskHandle(),.lock=portMUX_INITIALIZER_UNLOCKED,
        .status={.state=EG_BLE_STOPPED},.initialized=true};
    return &b->provider;
}
static esp_err_t fail(eg_ble_t *b,esp_err_t error)
{
    b->status.error=error;
    return eg_conn_report(b->connections,EG_CONN_BLE,b->generation,EG_CONN_FAILED,error);
}
static esp_err_t begin(eg_ble_t *b,unsigned id,uint8_t op,uint32_t ms,eg_ble_report_t *out,size_t cap)
{
    if(!mutable(b)||!leased(b,id)||b->status.state!=EG_BLE_READY)return ESP_ERR_INVALID_STATE;
    taskENTER_CRITICAL(&b->lock);
    if(b->fault||!b->synced||b->status.operation!=EG_BLE_NONE||b->sequence==UINT32_MAX){
        taskEXIT_CRITICAL(&b->lock);return ESP_ERR_INVALID_STATE;
    }
    b->token=++b->sequence;b->operation_owner=(uint8_t)id;
    b->status.operation=op;b->status.operation_error=ESP_OK;b->status.native_error=0;
    b->status.seen=b->status.dropped=b->status.stored=0;
    b->finished=false;b->head=b->count=0;b->output=out;b->capacity=(uint8_t)cap;
    taskEXIT_CRITICAL(&b->lock);
    b->deadline=deadline(ms+1000u);return ESP_OK;
}
static esp_err_t start_result(eg_ble_t *b,int rc)
{
    if(!rc)return ESP_OK;
    uint8_t op=close_op(b,ESP_FAIL);
    int cleanup=cancel_native(op);
    taskENTER_CRITICAL(&b->lock);b->status.native_error=cleanup?cleanup:rc;
    if(cleanup)b->fault=true;
    taskEXIT_CRITICAL(&b->lock);
    return cleanup?fail(b,ESP_FAIL):ESP_FAIL;
}
esp_err_t eg_ble_scan_begin(eg_ble_t *b,unsigned id,eg_ble_report_t *out,size_t cap,uint32_t ms)
{
    if(!out||!cap||cap>EG_BLE_SCAN_LIMIT||ms<100||ms>MAX_MS)return ESP_ERR_INVALID_ARG;
    esp_err_t err=begin(b,id,EG_BLE_SCAN,ms,out,cap);if(err)return err;
    const struct ble_gap_disc_params params={.itvl=160,.window=32,.passive=1,.filter_duplicates=1};
    return start_result(b,ble_gap_disc(BLE_OWN_ADDR_RANDOM,(int32_t)ms,&params,gap_event,(void*)(uintptr_t)b->token));
}
esp_err_t eg_ble_advertise(eg_ble_t *b,unsigned id,const uint8_t *data,size_t len,uint32_t ms)
{
    if(!data||!len||len>EG_BLE_ADV_LIMIT||ms<100||ms>MAX_MS)return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<len;){uint8_t n=data[i];if(!n||n>=len-i)return ESP_ERR_INVALID_ARG;i+=1u+n;}
    esp_err_t err=begin(b,id,EG_BLE_ADVERTISE,ms,NULL,0);if(err)return err;
    int rc=ble_gap_adv_set_data(data,(int)len);
    if(!rc){
        const struct ble_gap_adv_params params={.conn_mode=BLE_GAP_CONN_MODE_NON,.disc_mode=BLE_GAP_DISC_MODE_NON,
            .itvl_min=400,.itvl_max=480};
        rc=ble_gap_adv_start(BLE_OWN_ADDR_RANDOM,NULL,(int32_t)ms,&params,gap_event,(void*)(uintptr_t)b->token);
    }
    return start_result(b,rc);
}
static esp_err_t cancel(eg_ble_t *b,esp_err_t reason)
{
    uint8_t op=close_op(b,reason);
    int rc=cancel_native(op);
    if(rc){
        taskENTER_CRITICAL(&b->lock);b->status.native_error=rc;b->fault=true;taskEXIT_CRITICAL(&b->lock);
        return fail(b,ESP_FAIL);
    }
    return reason;
}
esp_err_t eg_ble_cancel(eg_ble_t *b,unsigned id)
{
    if(!mutable(b)||b->status.operation==EG_BLE_NONE||b->operation_owner!=id||!leased(b,id))
        return ESP_ERR_INVALID_STATE;
    taskENTER_CRITICAL(&b->lock);bool fault=b->fault;taskEXIT_CRITICAL(&b->lock);
    return fault?fail(b,ESP_FAIL):cancel(b,ESP_OK);
}
esp_err_t eg_ble_pump(eg_ble_t *b,TickType_t wait)
{
    if(!mutable(b))return ESP_ERR_INVALID_STATE;
    if(b->status.state==EG_BLE_STOPPED||b->status.state==EG_BLE_QUARANTINED)return ESP_OK;
    taskENTER_CRITICAL(&b->lock);bool pending=b->fault||b->count||b->finished||
        (b->status.state==EG_BLE_STARTING&&b->synced);taskEXIT_CRITICAL(&b->lock);
    if(!pending&&wait)(void)ulTaskNotifyTake(pdTRUE,remaining(b->deadline,wait));
    taskENTER_CRITICAL(&b->lock);
    bool fault=b->fault,synced=b->synced;
    taskEXIT_CRITICAL(&b->lock);
    if(fault)return fail(b,ESP_FAIL);
    if(b->status.state==EG_BLE_STARTING){
        if(synced){
            b->status.state=EG_BLE_READY;b->deadline=0;
            (void)eg_capabilities_set_ready(b->caps,EG_CAP_BLE,true);
            return eg_conn_report(b->connections,EG_CONN_BLE,b->generation,EG_CONN_READY,ESP_OK);
        }
        if(esp_timer_get_time()>=b->deadline)return fail(b,ESP_ERR_TIMEOUT);
        return ESP_OK;
    }
    if(b->status.operation==EG_BLE_NONE)return ESP_OK;
    if(!leased(b,b->operation_owner))return cancel(b,ESP_ERR_INVALID_STATE);
    /* Bound lock work to at most four records; output belongs to owner only. */
    taskENTER_CRITICAL(&b->lock);
    if(b->fault){taskEXIT_CRITICAL(&b->lock);return fail(b,ESP_FAIL);}
    for(unsigned n=0;n<EG_BLE_MAILBOX_LIMIT&&b->count;++n){
        if(b->output&&b->status.stored<b->capacity)b->output[b->status.stored++]=b->mailbox[b->head];
        else increment(&b->status.dropped);
        b->head=(uint8_t)((b->head+1)%EG_BLE_MAILBOX_LIMIT);--b->count;
    }
    bool done=b->finished;int reason=b->status.native_error;
    taskEXIT_CRITICAL(&b->lock);
    if(done){esp_err_t err=(reason==0||reason==BLE_HS_ETIMEOUT)?ESP_OK:ESP_FAIL;(void)close_op(b,err);return err;}
    if(b->deadline&&esp_timer_get_time()>=b->deadline)return cancel(b,ESP_ERR_TIMEOUT);
    return ESP_OK;
}
esp_err_t eg_ble_status(eg_ble_t *b,eg_ble_status_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_ble_status_t){0};if(!owner(b))return ESP_ERR_INVALID_STATE;
    taskENTER_CRITICAL(&b->lock);*out=b->status;taskEXIT_CRITICAL(&b->lock);
    return ESP_OK;
}
