#include "eg_peripheral_diagnostics.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_peripheral_diag_t)<=20,"peripheral diagnostics budget");
_Static_assert(sizeof(eg_peripheral_device_diag_t)<=12,"device diagnostics budget");
#endif
esp_err_t eg_peripheral_device_diagnostics(const eg_peripherals_t *m,const char *id,eg_peripheral_device_diag_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_peripheral_device_diag_t){0};
    if(!id||!id[0])return ESP_ERR_INVALID_ARG;
    if(!m||!m->initialized)return ESP_ERR_INVALID_STATE;
    out->availability=(uint8_t)eg_peripherals_availability(m,id);
    out->device=eg_peripherals_find(m,id);
    if(!out->device)return ESP_OK;
    for(unsigned n=0;n<m->provider_count;++n){
        const eg_peripheral_provider_t *p=&m->providers[n];
        if(p->kind==out->device->kind&&!strcmp(p->driver,out->device->driver)){out->measurements=p->measurements;break;}
    }
    /* The generic GPIO provider reads inputs only. Output authorization
     * remains a board binding, not a scalar measurement capability. */
    if(out->device->kind==EG_BOARD_GPIO&&out->device->config.gpio.output&&!strcmp(out->device->driver,"gpio"))out->measurements=0;
    return ESP_OK;
}
esp_err_t eg_peripheral_diagnostics(const eg_peripherals_t *m,eg_peripheral_diag_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_peripheral_diag_t){0};
    if(!m||!m->initialized||!m->caps)return ESP_ERR_INVALID_STATE;
    out->ready=(m->caps->ready&EG_CAP_PERIPHERALS)!=0;
    out->quiescent=eg_peripherals_quiescent(m);
    out->providers=m->provider_count;out->active_mask=m->occupied&~m->quarantined;
    out->quarantined_mask=m->quarantined;
    size_t n=eg_peripherals_count(m);out->configured=(uint8_t)n;
    for(size_t i=0;i<n;++i){
        const eg_board_device_t *d=eg_peripherals_at(m,i);
        switch(eg_peripherals_availability(m,d->id)){
        case EG_PERIPHERAL_IDLE:++out->idle;break;
        case EG_PERIPHERAL_ACTIVE:++out->active;break;
        case EG_PERIPHERAL_QUARANTINED:++out->quarantined;break;
        case EG_PERIPHERAL_MISSING_PROVIDER:++out->missing;break;
        case EG_PERIPHERAL_UNSUPPORTED:++out->unsupported;break;
        default:++out->unavailable;break;
        }
    }
    return ESP_OK;
}
