#pragma once
#include <stdbool.h>
#include "esp_err.h"
typedef struct esp_pm_lock *esp_pm_lock_handle_t;
typedef enum { ESP_PM_CPU_FREQ_MAX, ESP_PM_APB_FREQ_MAX, ESP_PM_NO_LIGHT_SLEEP } esp_pm_lock_type_t;
typedef struct { int max_freq_mhz, min_freq_mhz; bool light_sleep_enable; } esp_pm_config_t;
esp_err_t esp_pm_configure(const void *config);
esp_err_t esp_pm_lock_create(esp_pm_lock_type_t type,int arg,const char *name,esp_pm_lock_handle_t *out);
esp_err_t esp_pm_lock_acquire(esp_pm_lock_handle_t lock);
esp_err_t esp_pm_lock_release(esp_pm_lock_handle_t lock);
esp_err_t esp_pm_lock_delete(esp_pm_lock_handle_t lock);
/* Test-only instrumentation: a failure is injected before changing state. */
extern unsigned pm_created, pm_configured, pm_held, pm_acquires, pm_releases;
extern int pm_min, pm_max;
extern unsigned pm_fail_create, pm_fail_configure, pm_fail_acquire, pm_fail_release, pm_fail_delete;
