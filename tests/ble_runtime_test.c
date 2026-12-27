#include <assert.h>
#include <string.h>
#include "eg_ble_native.h"
#include "nimble/nimble_port.h"
#include "host/ble_hs.h"
#include "host/ble_hs_stop.h"
#include "host/ble_hs_id.h"
static int64_t now;
static unsigned starts,stops,cancels;
static int fail_stop,fail_init,fail_task;
static bool scanning,advertising;
static void (*worker)(void*);
static void *worker_arg,*token;
static ble_gap_event_fn *callback;
static struct ble_npl_eventq queue;
struct mock_hs_cfg ble_hs_cfg;
int64_t esp_timer_get_time(void){return now;}
TaskHandle_t xTaskGetCurrentTaskHandle(void){return &queue;}
void xTaskNotifyGive(TaskHandle_t t){assert(t==&queue);}
uint32_t ulTaskNotifyTake(int clear,TickType_t wait){(void)clear;now+=(int64_t)wait*1000;return 0;}
int xTaskCreatePinnedToCore(void (*fn)(void*),const char *name,unsigned stack,void *arg,unsigned prio,TaskHandle_t *out,int core)
{(void)name;(void)stack;(void)prio;(void)out;(void)core;worker=fn;worker_arg=arg;return !fail_task;}
void vTaskDelete(TaskHandle_t t){assert(!t);}
esp_err_t nimble_port_init(void){++starts;return fail_init?ESP_FAIL:ESP_OK;}
esp_err_t nimble_port_deinit(void){++stops;return ESP_OK;}
struct ble_npl_eventq *nimble_port_get_dflt_eventq(void){return &queue;}
struct ble_npl_event *ble_npl_eventq_get(struct ble_npl_eventq *q,uint32_t wait){(void)wait;return q->event;}
void ble_npl_eventq_put(struct ble_npl_eventq *q,struct ble_npl_event *e){q->event=e;worker(worker_arg);}
void ble_npl_event_init(struct ble_npl_event *e,void(*fn)(struct ble_npl_event *),void *arg){(void)arg;e->fn=fn;}
void ble_npl_event_deinit(struct ble_npl_event *e){e->fn=NULL;}
void ble_npl_event_run(struct ble_npl_event *e){e->fn(e);}
int ble_hs_stop(struct ble_hs_stop_listener *l,void (*cb)(int,void*),void *arg)
{(void)l;if(fail_stop)return 42;scanning=advertising=false;cb(0,arg);return 0;}
int ble_hs_id_gen_rnd(int nrpa,ble_addr_t *addr){assert(nrpa==1);*addr=(ble_addr_t){.val={1}};return 0;}
int ble_hs_id_set_rnd(const uint8_t *addr){assert(addr[0]==1);return 0;}
int ble_gap_disc(uint8_t addr,int32_t ms,const struct ble_gap_disc_params *p,ble_gap_event_fn *fn,void *arg)
{assert(addr==1&&ms>=100&&p->itvl==160&&p->window==32&&p->passive&&p->filter_duplicates);callback=fn;token=arg;scanning=true;return 0;}
int ble_gap_disc_cancel(void){++cancels;if(!scanning)return BLE_HS_EALREADY;scanning=false;return 0;}
int ble_gap_adv_set_data(const uint8_t *data,int len){assert(data&&len>0);return 0;}
int ble_gap_adv_start(uint8_t addr,const ble_addr_t *direct,int32_t ms,const struct ble_gap_adv_params *p,ble_gap_event_fn *fn,void *arg)
{assert(addr==1&&!direct&&ms>=100&&!p->conn_mode&&!p->disc_mode);callback=fn;token=arg;advertising=true;return 0;}
int ble_gap_adv_stop(void){if(!advertising)return BLE_HS_EALREADY;advertising=false;return 0;}
static void report(void *t){uint8_t data[]={2,1,6};struct ble_gap_event e={.type=BLE_GAP_EVENT_DISC,.disc={.rssi=-42,.length_data=3,.data=data}};callback(&e,t);}
static void complete(void){struct ble_gap_event e={.type=BLE_GAP_EVENT_ADV_COMPLETE,.adv_complete={.reason=BLE_HS_ETIMEOUT}};advertising=false;callback(&e,token);}
int main(void)
{
    eg_ble_t b={0};eg_connectivity_t c={0};eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,EG_CAP_BLE,EG_CAP_BLE,EG_CAP_BLE|EG_CAP_CONNECTIVITY));
    const eg_conn_provider_t *p=eg_ble_provider(&b,&c,&caps);assert(p&&starts==0);
    assert(!eg_conn_init(&c,p,1,EG_CONN_BIT(EG_CONN_BLE),&caps,NULL));
    assert(eg_conn_request(&c,EG_CONN_BLE,1)==ESP_ERR_INVALID_STATE);
    assert(!eg_conn_set_mode(&c,EG_CONN_BLE,EG_CONN_AUTO));
    assert(!eg_conn_request(&c,EG_CONN_BLE,1)&&starts==1&&!caps.ready);
    ble_hs_cfg.sync_cb();assert(!eg_ble_pump(&b,0)&&caps.ready==(EG_CAP_BLE|EG_CAP_CONNECTIVITY));
    eg_ble_report_t out[2];memset(out,0,sizeof(out));
    assert(!eg_ble_scan_begin(&b,1,out,2,100));void *old=token;
    for(int i=0;i<6;++i)report(token);
    assert(!out[0].length);assert(!eg_ble_pump(&b,0)&&out[0].rssi==-42);
    eg_ble_status_t s;assert(!eg_ble_status(&b,&s)&&s.seen==6&&s.stored==2&&s.dropped==4);
    assert(!eg_conn_request(&c,EG_CONN_BLE,2));
    assert(!eg_conn_release(&c,EG_CONN_BLE,1)&&!scanning&&c.occupied&&cancels==1);
    assert(!eg_conn_request(&c,EG_CONN_BLE,1));memset(out,0,sizeof(out));
    assert(!eg_ble_scan_begin(&b,1,out,2,100));report(old);assert(!eg_ble_pump(&b,0)&&!out[0].length);
    report(token);assert(!eg_ble_pump(&b,0)&&out[0].length==3);
    assert(!eg_ble_cancel(&b,1));
    uint8_t ad[]={2,1,6};assert(eg_ble_advertise(&b,1,ad,2,100)==ESP_ERR_INVALID_ARG);
    assert(!eg_ble_advertise(&b,1,ad,sizeof(ad),100));complete();assert(!eg_ble_pump(&b,0));
    assert(!eg_ble_status(&b,&s)&&s.operation==EG_BLE_NONE&&!s.operation_error);
    assert(!eg_conn_release(&c,EG_CONN_BLE,2));assert(!eg_conn_release(&c,EG_CONN_BLE,1)&&stops==1&&!caps.ready);
    fail_task=1;assert(eg_conn_request(&c,EG_CONN_BLE,1)==ESP_ERR_NO_MEM&&!c.occupied&&stops==2);
    fail_task=0;assert(!eg_conn_request(&c,EG_CONN_BLE,1));
    now+=6000000;assert(eg_ble_pump(&b,0)==ESP_ERR_TIMEOUT&&!c.occupied&&stops==3);
    assert(!eg_conn_request(&c,EG_CONN_BLE,1));ble_hs_cfg.sync_cb();assert(!eg_ble_pump(&b,0));
    assert(!eg_ble_scan_begin(&b,1,out,2,100));now+=2000000;
    assert(eg_ble_pump(&b,0)==ESP_ERR_TIMEOUT&&!b.output&&!scanning);
    assert(!eg_ble_status(&b,&s)&&s.operation_error==ESP_ERR_TIMEOUT);
    assert(!eg_ble_scan_begin(&b,1,out,2,100));
    for(unsigned i=0;i<UINT16_MAX+10u;++i)report(token);
    assert(!eg_ble_pump(&b,0)&&!eg_ble_status(&b,&s)&&s.seen==UINT16_MAX&&s.dropped==UINT16_MAX);
    assert(!eg_ble_cancel(&b,1));
    fail_stop=1;ble_hs_cfg.reset_cb(42);assert(eg_ble_pump(&b,0)==ESP_FAIL);
    eg_conn_diag_t d;assert(!eg_conn_diagnostic(&c,EG_CONN_BLE,&d)&&d.occupied&&!d.ready&&d.status.state==EG_CONN_QUARANTINED);
    assert(eg_conn_request(&c,EG_CONN_BLE,1)==ESP_ERR_INVALID_STATE);
    return 0;
}
