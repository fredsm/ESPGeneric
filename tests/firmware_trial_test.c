#include "eg_firmware_update.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include <assert.h>
#include <stdio.h>
static esp_partition_t app;
static esp_ota_img_states_t state=ESP_OTA_IMG_VALID;
static bool enabled,read_error,start_error,stop_error,create_error,delete_error;
static unsigned reads,creates,starts,stops,deletes,resets;
static esp_timer_create_args_t args;
const esp_partition_t *esp_ota_get_running_partition(void){return &app;}
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p,esp_ota_img_states_t *out){assert(p==&app);*out=state;return ESP_OK;}
esp_err_t eg_config_firmware_auto_read(bool *out){++reads;*out=enabled;return read_error?ESP_FAIL:ESP_OK;}
esp_err_t esp_timer_create(const esp_timer_create_args_t *a,esp_timer_handle_t *h)
{assert(a->callback);++creates;args=*a;*h=&args;return create_error?ESP_FAIL:ESP_OK;}
esp_err_t esp_timer_start_once(esp_timer_handle_t h,uint64_t delay){assert(h==&args&&delay==30000000);++starts;return start_error?ESP_FAIL:ESP_OK;}
esp_err_t esp_timer_stop(esp_timer_handle_t h){assert(h==&args);++stops;return stop_error?ESP_FAIL:ESP_OK;}
esp_err_t esp_timer_delete(esp_timer_handle_t h){assert(h==&args);++deletes;return delete_error?ESP_FAIL:ESP_OK;}
void esp_restart(void){++resets;}
int main(void)
{
    void *guard=NULL;
    assert(!eg_firmware_trial_arm(&guard)&&!guard&&!creates&&!reads);
    state=ESP_OTA_IMG_PENDING_VERIFY;
    assert(!eg_firmware_trial_arm(&guard)&&!guard&&!creates&&reads==1);
    enabled=true;read_error=true;assert(eg_firmware_trial_arm(&guard)&&!guard&&!creates);read_error=false;
    create_error=true;assert(eg_firmware_trial_arm(&guard)&&!guard&&creates==1&&!starts);create_error=false;
    start_error=true;assert(eg_firmware_trial_arm(&guard)&&!guard&&creates==2&&starts==1&&deletes==1);start_error=false;
    assert(!eg_firmware_trial_arm(&guard)&&guard==&args&&starts==2);
    args.callback(args.arg);assert(resets==1);
    stop_error=true;assert(eg_firmware_trial_disarm(guard)&&stops==1&&deletes==1);stop_error=false;
    delete_error=true;assert(eg_firmware_trial_disarm(guard)&&stops==2&&deletes==2);delete_error=false;
    assert(!eg_firmware_trial_disarm(guard)&&stops==3&&deletes==3);
    assert(eg_firmware_trial_disarm(NULL));
    puts("Optional native trial deadline policy passed");return 0;
}
