#include "eg_ota_console.h"
#include "eg_ota_management.h"
#include "esp_ota_ops.h"
#include <assert.h>
#include <string.h>
static unsigned calls;
static uint32_t last;
static bool ready=true;
static unsigned native_boot;
static esp_ota_img_states_t native_state[2]={ESP_OTA_IMG_VALID,ESP_OTA_IMG_VALID};
static const esp_partition_t slots[]={
 {.type=ESP_PARTITION_TYPE_APP,.subtype=ESP_PARTITION_SUBTYPE_APP_OTA_0,.address=0x10000,.size=EG_OTA_SLOT_BYTES},
 {.type=ESP_PARTITION_TYPE_APP,.subtype=ESP_PARTITION_SUBTYPE_APP_OTA_1,.address=0x220000,.size=EG_OTA_SLOT_BYTES}};
const esp_partition_t *esp_ota_get_running_partition(void){return &slots[0];}
const esp_partition_t *esp_ota_get_boot_partition(void){return &slots[native_boot];}
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p,esp_ota_img_states_t *state)
{assert(p==&slots[0]||p==&slots[1]);*state=native_state[p==&slots[1]];return ESP_OK;}
bool eg_ota_status(const eg_ota_t *o,eg_ota_status_t *s){*s=o->status;return ready;}
bool eg_ota_progress(const eg_ota_t *o,eg_ota_progress_t *p){*p=o->progress;return true;}
eg_ota_trial_t eg_ota_trial_status(const eg_ota_t *o){return (eg_ota_trial_t)o->trial;}
esp_err_t eg_ota_cancel(eg_ota_t *o,uint32_t tok){(void)o;calls++;last=tok;return ESP_OK;}
esp_err_t eg_ota_activate(eg_ota_t *o,uint32_t tok,void *buf,size_t n)
{assert(buf&&n==EG_OTA_ACTIVATION_BUFFER_BYTES);calls++;last=tok;o->status.boot_slot=1;o->progress.state=EG_OTA_ACTIVATED;native_boot=1;native_state[1]=ESP_OTA_IMG_NEW;return ESP_OK;}
esp_err_t eg_ota_trial_accept(eg_ota_t *o,bool healthy){assert(healthy);calls++;o->trial=EG_OTA_TRIAL_VALID;return ESP_OK;}
esp_err_t eg_ota_trial_reject(eg_ota_t *o){calls++;o->trial=EG_OTA_TRIAL_REJECTED;return ESP_OK;}
int main(void)
{
    eg_capabilities_t caps={.compiled=EG_CAP_MANAGEMENT|EG_CAP_OTA,.ready=EG_CAP_OTA};
    eg_ota_t ota={.status={.running_slot=0,.boot_slot=0,.inactive_slot=1,.slot_bytes=EG_OTA_SLOT_BYTES},
        .progress={.token=42,.state=EG_OTA_STAGED},.trial=EG_OTA_TRIAL_VALID};
    const eg_manager_t core={.name="core",.id=0,.flags=EG_MANAGER_REQUIRED};
    eg_lifecycle_t lc={.mode=EG_BOOT_NORMAL,.valid=true,.attempted=true,.managers=&core,.count=1};
    lc.states[0]=EG_MANAGER_ACTIVE;
    eg_ota_management_t ctx={&ota,&lc};
    eg_management_operation_t ops[]={
      {.id=EG_MGMT_OP_OTA_STATUS,.name="ota-status",.group=EG_MGMT_OTA,.access=EG_MGMT_READ,
       .response_max=EG_OTA_MANAGE_STATUS_BYTES,.handle=eg_ota_manage_status,.context=&ctx},
      {.id=EG_MGMT_OP_OTA_COMMAND,.name="ota-command",.group=EG_MGMT_OTA,.access=EG_MGMT_WRITE,
       .request_size=5,.handle=eg_ota_manage_command,.context=&ctx}};
    eg_management_t mgr={0};assert(eg_management_init(&mgr,ops,2,&caps,NULL)==EG_MGMT_OK);
    eg_management_policy_t policy={.enabled=true,.read_groups=EG_MGMT_GROUP(EG_MGMT_OTA)};
    assert(eg_management_set_policy(&mgr,policy)==EG_MGMT_OK);
    uint32_t token;
    uint8_t cmd[5]={EG_OTA_CMD_ACTIVATE,42};
    assert(eg_management_submit(&mgr,EG_MGMT_REMOTE,EG_MGMT_OP_OTA_STATUS,NULL,0,&token)==EG_MGMT_DENIED);
    assert(eg_management_submit(&mgr,EG_MGMT_LOCAL,EG_MGMT_OP_OTA_COMMAND,cmd,5,&token)==EG_MGMT_DENIED);
    assert(!calls);
    eg_management_value_t out;
    assert(!eg_ota_manage_status(&ctx,NULL,0,&out)&&out.length==32&&out.bytes[8]==42&&out.bytes[7]==0);
    assert(!eg_ota_manage_public_status(&ctx,NULL,0,&out)&&out.bytes[8]==0&&out.bytes[9]==0);
    ready=false;assert(!eg_ota_manage_status(&ctx,NULL,0,&out)&&!out.bytes[1]&&out.bytes[4]==255);ready=true;
    lc.mode=EG_BOOT_DEGRADED;
    assert(eg_ota_manage_command(&ctx,cmd,5,&out)==ESP_ERR_INVALID_STATE);
    cmd[0]=EG_OTA_CMD_ACCEPT;cmd[1]=1;
    assert(eg_ota_manage_command(&ctx,cmd,5,&out)==ESP_ERR_INVALID_STATE);
    lc.mode=EG_BOOT_NORMAL;cmd[1]=0;
    assert(eg_ota_manage_command(&ctx,cmd,5,&out)==ESP_ERR_INVALID_ARG);
    assert(!calls);
    bool restart=false;
    char invalid[]="ota activate 4294967296",activate[]="ota activate 42",restart_line[]="ota restart confirm";
    assert(eg_ota_console_line(invalid,&mgr,&ctx,&restart)&&!calls);
    assert(eg_ota_console_line(restart_line,&mgr,&ctx,&restart)&&!restart);
    assert(eg_ota_console_line(activate,&mgr,&ctx,&restart)&&calls==1&&last==42);
    assert(mgr.policy.write_groups==0&&eg_ota_manage_restart_ready(&ctx));
    native_boot=0;assert(!eg_ota_manage_restart_ready(&ctx));
    assert(!eg_ota_manage_status(&ctx,NULL,0,&out)&&out.bytes[7]==1); /* cached wire unchanged */
    native_boot=1;
    assert(eg_ota_console_line(restart_line,&mgr,&ctx,&restart)&&restart);
    ota.progress.cleanup_error=ESP_FAIL;assert(!eg_ota_manage_restart_ready(&ctx));
    ready=false;assert(!eg_ota_manage_restart_ready(&ctx));ready=true;
    cmd[0]=EG_OTA_CMD_REJECT;cmd[1]=1;assert(!eg_ota_manage_command(&ctx,cmd,5,&out)&&calls==2);
    cmd[0]=EG_OTA_CMD_ACCEPT;assert(!eg_ota_manage_command(&ctx,cmd,5,&out)&&calls==3);
    cmd[0]=EG_OTA_CMD_CANCEL;cmd[1]=9;assert(!eg_ota_manage_command(&ctx,cmd,5,&out)&&calls==4&&last==9);
    return 0;
}
