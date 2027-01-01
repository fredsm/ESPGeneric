/* Runs only in the firmware owner task. No publisher is trusted by default. */
#include "eg_manager_store.h"
#ifdef EG_INSPECTOR
#include "inspector_adapter.inc"
#endif
static eg_managers_t ui_managers;
static esp_err_t manager_service(unsigned k,const mg_state_t *v);
static esp_err_t manager_store(unsigned k,bool write,void *p,size_t bytes)
{
    if(write && !eg_config_writable(&config))return ESP_ERR_INVALID_STATE;
#ifdef EG_INSPECTOR
    if(k==MG_EXPORT)return eg_inspector_exchange(&inspector,write,p,bytes);
#else
    if(k==MG_EXPORT)return ESP_ERR_NOT_SUPPORTED;
#endif
    if(k<MG_BUNDLES)return eg_manager_store(k,write,p,bytes);
    if(!write)return ESP_ERR_NOT_FOUND; /* Already loaded by the owning services. */
    eg_config_save_result_t r=EG_SAVE_BLOCKED;
    if(k==MG_BUNDLES){
        eg_tool_prefs_t candidate=tool_prefs;
        candidate.disabled_addons=*(uint32_t *)p;
        r=eg_tool_prefs_save(&saved_tool_prefs,&config,candidate);
    }
#ifdef EG_BUILD_HAS_PRESENTATION_POWER
    if(k==MG_DISPLAY){
        const mg_display_t *d=p;
        r=eg_presentation_config_save(&presentation_config,&config,
            (eg_presentation_config_t){.brightness=d->brightness,.timeout_seconds=d->timeout});
    }
#endif
    if(k==MG_POWER){
        eg_config_t v=config.value;
        v.power_saving=*(uint8_t *)p;
        r=eg_config_save(&config,v);
    }
    return r==EG_SAVE_OK || r==EG_SAVE_UNCHANGED?ESP_OK:ESP_FAIL;
}
static bool manager_grant(unsigned k,size_t n)
{
    (void)k;
#ifdef EG_WORK_MONITOR
    if(eg_work_pressure())return false;
#endif
    return n<=sizeof(mg_profiles_t)+8;
}
static void manager_start(void)
{
    eg_managers_init(&ui_managers,&addons,(mg_adapter_t){
        .store=manager_store,.apply=manager_service,.grant=manager_grant,.board=eg_board_info()->id,
#ifdef CONFIG_IDF_TARGET_ESP32P4
        .target=2
#else
        .target=1
#endif
    });
}
