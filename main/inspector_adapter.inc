#include "eg_inspector.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#ifdef EG_LIMIT_TRANSFER_MAX
#include "eg_workload.h"
#endif
static eg_inspector_t inspector;
static size_t inspector_grant(bool low)
{
#ifdef EG_LIMIT_TRANSFER_MAX
    return EG_WORK_ALLOWANCE(TRANSFER,EG_FS_IO_MAX,EG_RESOURCE_BYTES,low);
#else
    return low?64:512;
#endif
}
static void sample_owner(void)
{
    inspector.stack=uxTaskGetStackHighWaterMark(NULL);
#ifdef EG_WORK_MONITOR
    uint32_t w[EG_PRESSURE_WORDS];
    for(unsigned i=0;i<2;i++)if(eg_work_page(i,w)){
        inspector.monitored=true;
        inspector.tracked[i]=w[9];inspector.owners[i]=w[11];
        if(!i){inspector.reason=w[12];inspector.recoveries=w[14];}
    }
    if(eg_work_page(2,w))inspector.refusals=w[8];
#endif
}
static esp_err_t save_boot(eg_boot_log_t *log)
{
    return eg_config_writable(&config)?eg_manager_store(5,true,log,sizeof(*log)):ESP_ERR_INVALID_STATE;
}
static void inspector_start(void)
{
    eg_inspector_t *x=&inspector;
    x->fs=&storage;x->events=&events;x->exchange=1;
    x->sample=sample_owner;x->build=eg_system_info()->version;
    x->grant=inspector_grant;x->faults=capacity.faults;
#ifdef EG_LIMIT_TRANSFER_MAX
    x->transfer_min=EG_LIMIT_TRANSFER_MIN;x->transfer_max=EG_LIMIT_TRANSFER_MAX;x->percent=EG_LIMIT_TRANSFER_PCT;
#else
    x->transfer_min=64;x->transfer_max=512;x->percent=13;
#endif
    x->reset=esp_reset_reason();
    eg_boot_log_t *log=&x->log;
    esp_err_t e=eg_manager_store(5,false,log,sizeof(*log));
    bool valid=e==ESP_ERR_NOT_FOUND || (!e && log->version==1 && log->crashes<=log->boots);
    if(e || !valid)*log=(eg_boot_log_t){.version=1};
    log->boots++;
    if(x->reset==ESP_RST_PANIC || x->reset==ESP_RST_INT_WDT || x->reset==ESP_RST_TASK_WDT || x->reset==ESP_RST_WDT){
        memmove(log->reason+1,log->reason,3*sizeof(log->reason[0]));
        log->reason[0]=x->reset;log->crashes++;
    }
    x->persistent=valid && !save_boot(log);
    x->save=save_boot;
    eg_events_subscribe(&events,EG_EVENT_ANY,eg_inspector_event,x);
}
