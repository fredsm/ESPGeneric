#include "eg_firmware_update.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "esp_system.h"

#define TRIAL_DEADLINE_US UINT64_C(30000000)
/* Unlike healthy acceptance, expiry only resets an unconfirmed trial. The
 * native bootloader owns fallback; no app/partition writes in this callback. */
static void expire(void *arg){(void)arg;esp_restart();}
esp_err_t eg_firmware_trial_arm(void **guard)
{
    if(!guard)return ESP_ERR_INVALID_ARG;
    *guard=NULL;
    const esp_partition_t *p=esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if(!p||esp_ota_get_state_partition(p,&state)||state!=ESP_OTA_IMG_PENDING_VERIFY)return ESP_OK;
    bool enabled;esp_err_t e=eg_config_firmware_auto_read(&enabled);
    if(e||!enabled)return e;
    esp_timer_handle_t timer=NULL;
    const esp_timer_create_args_t args={.callback=expire,.name="fw-trial"};
    e=esp_timer_create(&args,&timer);if(e)return e;
    e=esp_timer_start_once(timer,TRIAL_DEADLINE_US);
    if(e){esp_err_t cleanup=esp_timer_delete(timer);return cleanup?cleanup:e;}
    *guard=timer;return ESP_OK;
}
esp_err_t eg_firmware_trial_disarm(void *guard)
{
    if(!guard)return ESP_ERR_INVALID_ARG;
    esp_timer_handle_t timer=guard;
    esp_err_t e=esp_timer_stop(timer);if(e)return e;
    return esp_timer_delete(timer);
}
