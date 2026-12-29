#include "eg_ota_management.h"

static void put(uint8_t *p,uint32_t v)
{for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t get(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
esp_err_t eg_ota_manage_status(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    (void)p;
    const eg_ota_management_t *m=ctx;
    if(!m||!m->ota||!out||n)return ESP_ERR_INVALID_ARG;
    eg_ota_progress_t progress;
    if(!eg_ota_progress(m->ota,&progress))return ESP_ERR_INVALID_STATE;
    eg_ota_status_t status={0};
    bool ready=eg_ota_status(m->ota,&status);
    *out=(eg_management_value_t){.length=EG_OTA_MANAGE_STATUS_BYTES};
    out->bytes[0]=1;out->bytes[1]=ready;out->bytes[2]=progress.state;
    out->bytes[3]=(uint8_t)eg_ota_trial_status(m->ota);
    out->bytes[4]=ready?status.running_slot:UINT8_MAX;
    out->bytes[5]=ready?status.boot_slot:UINT8_MAX;
    out->bytes[6]=ready?status.inactive_slot:UINT8_MAX;
    out->bytes[7]=eg_ota_manage_restart_ready(m);
    put(out->bytes+8,progress.token);put(out->bytes+12,progress.image_bytes);
    put(out->bytes+16,progress.written_bytes);put(out->bytes+20,(uint32_t)progress.error);
    put(out->bytes+24,(uint32_t)progress.cleanup_error);put(out->bytes+28,status.slot_bytes);
    return ESP_OK;
}
esp_err_t eg_ota_manage_public_status(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    esp_err_t e=eg_ota_manage_status(ctx,p,n,out);
    if(!e)put(out->bytes+8,0); /* boot-local approval token is never remote */
    return e;
}
bool eg_ota_manage_restart_ready(const eg_ota_management_t *m)
{
    eg_ota_status_t s;eg_ota_progress_t p;
    return m&&m->ota&&eg_ota_status(m->ota,&s)&&eg_ota_progress(m->ota,&p)&&
        s.running_slot!=s.boot_slot&&!p.cleanup_error&&
        (p.state==EG_OTA_ACTIVATED||p.state==EG_OTA_ROLLBACK_SELECTED);
}
esp_err_t eg_ota_manage_command(void *ctx,const uint8_t *p,size_t n,eg_management_value_t *out)
{
    const eg_ota_management_t *m=ctx;
    if(!m||!m->ota||!m->lifecycle||!p||!out||n!=EG_OTA_MANAGE_COMMAND_BYTES)return ESP_ERR_INVALID_ARG;
    uint32_t val=get(p+1);
    switch(p[0]){
    case EG_OTA_CMD_CANCEL:return val?eg_ota_cancel(m->ota,val):ESP_ERR_INVALID_ARG;
    case EG_OTA_CMD_ACTIVATE:{
        if(!val)return ESP_ERR_INVALID_ARG;
        if(m->lifecycle->mode!=EG_BOOT_NORMAL)return ESP_ERR_INVALID_STATE;
        uint8_t scratch[EG_OTA_ACTIVATION_BUFFER_BYTES];
        return eg_ota_activate(m->ota,val,scratch,sizeof(scratch));
    }
    case EG_OTA_CMD_ACCEPT:
        if(val!=1)return ESP_ERR_INVALID_ARG;
        if(m->lifecycle->mode!=EG_BOOT_NORMAL)return ESP_ERR_INVALID_STATE;
        return eg_ota_trial_accept(m->ota,true);
    case EG_OTA_CMD_REJECT:
        return val==1?eg_ota_trial_reject(m->ota):ESP_ERR_INVALID_ARG;
    default:return ESP_ERR_INVALID_ARG;
    }
}
