#include "eg_firmware_backend.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_firmware_t)<=12,"firmware facade RAM budget");
_Static_assert(sizeof(eg_firmware_status_t)<=8,"firmware status budget");
#endif

static bool owner_ready(const eg_lifecycle_t *lc,bool normal)
{
    if(!lc||!lc->valid||!lc->attempted||lc->busy||!lc->managers||!lc->count||
       lc->count>EG_MANAGER_LIMIT||lc->mode<EG_BOOT_NORMAL||lc->mode>EG_BOOT_SAFE||
       (lc->events&&lc->events->dispatching))return false;
    if(!normal)return true;
    if(lc->mode!=EG_BOOT_NORMAL)return false;
    /* Shutdown can leave mode NORMAL; verify every boot-enabled manager
     * still active, rather than treating the cached boot mode as health. */
    for(unsigned i=0;i<lc->count;++i){
        const eg_manager_t *m=&lc->managers[i];
        if(m->id>=EG_MANAGER_LIMIT)return false;
        if((m->flags&(EG_MANAGER_REQUIRED|EG_MANAGER_BOOT))&&
           (lc->states[m->id]!=EG_MANAGER_ACTIVE||lc->errors[m->id]))return false;
    }
    return true;
}
esp_err_t eg_firmware_bind(eg_firmware_t *fw,const eg_firmware_backend_t *backend,void *ctx)
{
    if(!fw||!backend)return ESP_ERR_INVALID_ARG;
    if(fw->backend||fw->context||fw->flags)return ESP_ERR_INVALID_STATE;
    *fw=(eg_firmware_t){.backend=backend,.context=ctx};return ESP_OK;
}
esp_err_t eg_firmware_status(const eg_firmware_t *fw,eg_firmware_status_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_firmware_status_t){.running=EG_FW_SLOT_UNKNOWN,.boot=EG_FW_SLOT_UNKNOWN};
    if(!fw||!fw->backend)return ESP_ERR_INVALID_STATE;
    out->strategy=fw->backend->strategy;
    return fw->backend->status(fw,out);
}
eg_firmware_health_state_t eg_firmware_health(const eg_lifecycle_t *lc,const eg_firmware_health_t *h)
{
    if(!owner_ready(lc,true)||!h||!(h->required&EG_FW_CHECK_SELF_TEST)||
       ((h->passed|h->failed)&~h->required)||(h->passed&h->failed))return EG_FW_HEALTH_BLOCKED;
    if(h->failed)return EG_FW_HEALTH_FAILED;
    return h->passed==h->required?EG_FW_HEALTH_READY:EG_FW_HEALTH_WAITING;
}
esp_err_t eg_firmware_activate(eg_firmware_t *fw,const eg_lifecycle_t *lc,uint32_t token,void *scratch,size_t capacity)
{
    if(!fw||!fw->backend||!owner_ready(lc,true))return ESP_ERR_INVALID_STATE;
    return fw->backend->activate(fw,token,scratch,capacity);
}
esp_err_t eg_firmware_accept(eg_firmware_t *fw,const eg_lifecycle_t *lc,const eg_firmware_health_t *h)
{
    if(!fw||!fw->backend||eg_firmware_health(lc,h)!=EG_FW_HEALTH_READY)return ESP_ERR_INVALID_STATE;
    return fw->backend->accept(fw);
}
esp_err_t eg_firmware_reject(eg_firmware_t *fw,const eg_lifecycle_t *lc)
{
    if(!fw||!fw->backend||!owner_ready(lc,false))return ESP_ERR_INVALID_STATE;
    return fw->backend->reject(fw);
}
bool eg_firmware_restart_ready(const eg_firmware_t *fw)
{
    eg_firmware_status_t status;
    return !eg_firmware_status(fw,&status)&&status.phase==EG_FW_RESTART_SELECTED&&status.restart_ready;
}
