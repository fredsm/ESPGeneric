#include <assert.h>
#include <stddef.h>
#include "esp_pm.h"

struct esp_pm_lock { unsigned bit; bool live, held; };
static struct esp_pm_lock locks[2];
unsigned pm_created, pm_configured, pm_held, pm_acquires, pm_releases;
int pm_min, pm_max;
unsigned pm_fail_create, pm_fail_configure, pm_fail_acquire, pm_fail_release, pm_fail_delete;

esp_err_t esp_pm_configure(const void *ptr)
{
    const esp_pm_config_t *c=ptr;
    assert(c&&!c->light_sleep_enable&&c->max_freq_mhz>=c->min_freq_mhz);
    if (pm_fail_configure) { --pm_fail_configure; return ESP_FAIL; }
    ++pm_configured;pm_min=c->min_freq_mhz;pm_max=c->max_freq_mhz;
    return ESP_OK;
}
esp_err_t esp_pm_lock_create(esp_pm_lock_type_t type,int arg,const char *name,esp_pm_lock_handle_t *out)
{
    assert(arg==0&&name&&out&&(type==ESP_PM_CPU_FREQ_MAX||type==ESP_PM_NO_LIGHT_SLEEP));
    if (pm_fail_create&&!--pm_fail_create) return ESP_ERR_NO_MEM;
    unsigned index=type==ESP_PM_CPU_FREQ_MAX?0:1;
    assert(!locks[index].live);
    locks[index]=(struct esp_pm_lock){.bit=1u<<index,.live=true};
    *out=&locks[index];++pm_created;
    return ESP_OK;
}
esp_err_t esp_pm_lock_acquire(esp_pm_lock_handle_t lock)
{
    assert(lock&&lock->live&&!lock->held);
    if (pm_fail_acquire&lock->bit) {pm_fail_acquire&=~lock->bit;return ESP_FAIL;}
    lock->held=true;pm_held|=lock->bit;++pm_acquires;
    return ESP_OK;
}
esp_err_t esp_pm_lock_release(esp_pm_lock_handle_t lock)
{
    assert(lock&&lock->live&&lock->held);
    if (pm_fail_release&lock->bit) {pm_fail_release&=~lock->bit;return ESP_FAIL;}
    lock->held=false;pm_held&=~lock->bit;++pm_releases;
    return ESP_OK;
}
esp_err_t esp_pm_lock_delete(esp_pm_lock_handle_t lock)
{
    assert(lock&&lock->live&&!lock->held);
    if (pm_fail_delete&lock->bit) {pm_fail_delete&=~lock->bit;return ESP_FAIL;}
    lock->live=false;--pm_created;
    return ESP_OK;
}
