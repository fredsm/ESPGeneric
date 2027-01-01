#include "eg_power.h"
#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
#endif
#include <stddef.h>
#include "eg_system.h"
#include "esp_pm.h"
#include "sdkconfig.h"

#if !CONFIG_PM_ENABLE || CONFIG_PM_DFS_INIT_AUTO || CONFIG_PM_PROFILING || CONFIG_PM_TRACE || \
    CONFIG_PM_POWER_DOWN_CPU_IN_LIGHT_SLEEP || CONFIG_PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP
#error Power requires explicit native PM without automatic startup or instrumentation; use a fresh build directory
#endif

#if CONFIG_IDF_TARGET_ESP32S3
#define EG_MIN_MHZ 80
#elif CONFIG_IDF_TARGET_ESP32P4
/* P4 supports the XTAL floor on both PLL/revision families. */
#define EG_MIN_MHZ 40
#else
#error Unsupported native power target
#endif
#define EG_MAX_MHZ CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ
_Static_assert(EG_MAX_MHZ >= EG_MIN_MHZ, "invalid CPU frequency envelope");

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_power_t) <= 96, "power policy context must remain compact");
#endif

/* SDK locks are refcounted; the manager takes each lock at most once.
 * CPU_MAX itself prevents automatic light sleep; independent NO_SLEEP
 * owners use the other lock. Acquire before release when switching holds. */
static uint8_t desired(uint32_t performance, uint32_t no_sleep)
{
    return (performance ? EG_POWER_REQUIRE_PERFORMANCE : 0) |
           (no_sleep ? EG_POWER_REQUIRE_NO_SLEEP : 0);
}

static esp_err_t sync_locks(eg_power_t *m, uint8_t target)
{
    for (unsigned acquire=1; ; --acquire) {
        for (unsigned bit=1; bit<=EG_POWER_REQUIRE_NO_SLEEP; bit<<=1) {
            if (!((m->native_locks^target)&bit) || !!(target&bit)!=!!acquire) continue;
            esp_pm_lock_handle_t lock=bit==EG_POWER_REQUIRE_PERFORMANCE ? m->cpu_lock : m->sleep_lock;
            esp_err_t err=acquire ? esp_pm_lock_acquire(lock) : esp_pm_lock_release(lock);
            if (err!=ESP_OK) return err;
            m->native_locks^=bit;
        }
        if (!acquire) break;
    }
    return ESP_OK;
}

static esp_err_t configure(int minimum)
{
    const esp_pm_config_t config={.min_freq_mhz=minimum,.max_freq_mhz=EG_MAX_MHZ,
                                 .light_sleep_enable=false};
    return esp_pm_configure(&config);
}

/* Delete only our unheld handles. A failed cleanup retains the handle for
 * explicit retry, never silently abandons it or clears readiness. */
static esp_err_t delete_locks(eg_power_t *m)
{
    if (m->sleep_lock) {
        esp_err_t err=esp_pm_lock_delete(m->sleep_lock);
        if (err!=ESP_OK) return err;
        m->sleep_lock=NULL;
    }
    if (m->cpu_lock) {
        esp_err_t err=esp_pm_lock_delete(m->cpu_lock);
        if (err!=ESP_OK) return err;
        m->cpu_lock=NULL;
    }
    return ESP_OK;
}

static bool native_ready(const eg_power_t *m)
{
    return m->native_configured && m->cpu_lock && m->sleep_lock &&
        m->native_locks==desired(m->performance_owners,m->no_sleep_owners);
}

static bool mutable(const eg_power_t *m)
{
    return m && m->initialized && m->running && m->native_configured &&
        m->cpu_lock && m->sleep_lock && !m->sleep_busy && !(m->events && m->events->dispatching);
}

static uint8_t profile(const eg_power_t *m)
{
    if (!m->running) return EG_POWER_NORMAL;
    if (m->performance_owners) return EG_POWER_PERFORMANCE;
    return m->power_saving ? EG_POWER_SAVING : EG_POWER_NORMAL;
}

/* A clock anomaly cannot advance idle eligibility. Requests can still be
 * revoked safely; status reports the invalid clock and denies sleep policy. */
static void mark(eg_power_t *m)
{
    uint64_t now=eg_system_uptime_us();
    if (now>=m->last_activity_us) m->last_activity_us=now;
}

static void publish(eg_power_t *m, uint8_t reason)
{
#ifdef EG_WORK_MONITOR
    eg_work_power(m->running && m->power_saving,m->performance_owners,m->no_sleep_owners);
#endif
    if (m->events)
        (void)eg_events_post(m->events, (eg_event_t){EG_EVENT_POWER_POLICY,reason,
                                                   profile(m),m->power_saving});
}

esp_err_t eg_power_init(eg_power_t *m, eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps) return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) ||
        !(caps->compiled & EG_CAP_POWER) || (caps->ready & EG_CAP_POWER))
        return ESP_ERR_INVALID_STATE;
    esp_err_t err=esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX,0,"eg_cpu",&m->cpu_lock);
    if (err==ESP_OK) err=esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP,0,"eg_awake",&m->sleep_lock);
    if (err==ESP_OK) err=configure(EG_MIN_MHZ);
    if (err!=ESP_OK) {
        /* Valid, unheld SDK handles cannot fail deletion. Preserve unexpected
         * cleanup failure for explicit shutdown without advertising readiness. */
        esp_err_t cleanup=delete_locks(m);
        if (cleanup!=ESP_OK) { m->initialized=true; m->events=events; }
        return err;
    }
    *m=(eg_power_t){.last_activity_us=eg_system_uptime_us(),.capabilities=caps,
        .cpu_lock=m->cpu_lock,.sleep_lock=m->sleep_lock,.native_configured=true,
        .events=events,.initialized=true,.running=true};
    (void)eg_capabilities_set_ready(caps,EG_CAP_POWER,true);
    return ESP_OK;
}

esp_err_t eg_power_set_saving(eg_power_t *m, bool enabled)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (m->power_saving!=enabled) {
        m->power_saving=enabled;
        mark(m);
        publish(m,EG_POWER_EVENT_SETTING);
    }
    return ESP_OK;
}

static esp_err_t requirements(eg_power_t *m, unsigned id, unsigned flags, bool acquire)
{
    if (id>=EG_POWER_OWNER_LIMIT || !flags || (flags&~EG_POWER_REQUIRE_ALL))
        return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    uint32_t bit=UINT32_C(1)<<id;
    uint32_t performance=m->performance_owners, no_sleep=m->no_sleep_owners;
    if (flags&EG_POWER_REQUIRE_PERFORMANCE)
        performance=acquire ? performance|bit : performance&~bit;
    if (flags&EG_POWER_REQUIRE_NO_SLEEP)
        no_sleep=acquire ? no_sleep|bit : no_sleep&~bit;
    esp_err_t err=sync_locks(m,desired(performance,no_sleep));
    if (err!=ESP_OK) {
#ifdef EG_WORK_MONITOR
        eg_work_refused(EG_REFUSE_POWER);
#endif
        /* Keep logical ownership unchanged. If rollback fails status exposes
         * the mismatch, and the next request/release can reconcile it. */
        (void)sync_locks(m,desired(m->performance_owners,m->no_sleep_owners));
        return err;
    }
    if (performance!=m->performance_owners || no_sleep!=m->no_sleep_owners) {
        m->performance_owners=performance;
        m->no_sleep_owners=no_sleep;
        mark(m);
        publish(m,EG_POWER_EVENT_REQUIREMENTS);
    }
    return ESP_OK;
}

esp_err_t eg_power_request(eg_power_t *m, unsigned id, unsigned flags)
{
    return requirements(m,id,flags,true);
}

esp_err_t eg_power_release(eg_power_t *m, unsigned id, unsigned flags)
{
    return requirements(m,id,flags,false);
}

#ifdef EG_WORK_MONITOR
esp_err_t eg_power_paint(eg_power_t *m,unsigned owner,bool begin)
{
    if(!mutable(m)||owner>=EG_POWER_OWNER_LIMIT)return ESP_ERR_INVALID_STATE;
    if(!begin)return eg_power_release(m,owner,EG_POWER_REQUIRE_PERFORMANCE);
    if(m->power_saving || (m->performance_owners&(UINT32_C(1)<<owner)) || eg_work_pressure())
        return ESP_ERR_INVALID_STATE;
    return eg_power_request(m,owner,EG_POWER_REQUIRE_PERFORMANCE);
}
#endif

esp_err_t eg_power_activity(eg_power_t *m)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    uint64_t now=eg_system_uptime_us();
    if (now<m->last_activity_us) return ESP_ERR_INVALID_STATE;
    m->last_activity_us=now;
    return ESP_OK;
}

esp_err_t eg_power_status(const eg_power_t *m, eg_power_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_power_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    uint64_t now=eg_system_uptime_us();
    bool clock_valid=now>=m->last_activity_us;
    uint8_t effective=profile(m);
    bool ready=native_ready(m);
    *out=(eg_power_status_t){.last_activity_us=m->last_activity_us,
        .idle_us=clock_valid ? now-m->last_activity_us : 0,
        .performance_owners=m->performance_owners,.no_sleep_owners=m->no_sleep_owners,
        .profile=effective,.power_saving=m->power_saving,.running=m->running,
        .native_ready=ready,.native_locks=m->native_locks,
        .sleep_bound=m->sleep_resources!=NULL,.sleep_entry_available=m->running && m->sleep_entry_available,
        .sleep_cleanup_pending=m->sleep_pending!=0,
        .boot_wake_reason=m->boot_wake_reason,
        .boot_wake_gpio=m->sleep_resources ? m->boot_wake_gpio : EG_POWER_WAKE_NO_GPIO,
        .min_freq_mhz=m->native_configured ? EG_MIN_MHZ : 0,
        .max_freq_mhz=m->native_configured ? EG_MAX_MHZ : 0,
        .clock_valid=clock_valid,.policy_allows_light_sleep=
            m->running && ready && clock_valid && !m->sleep_pending && !m->sleep_busy && effective==EG_POWER_SAVING && !m->no_sleep_owners};
    return ESP_OK;
}

esp_err_t eg_power_shutdown(eg_power_t *m)
{
    if (!m || !m->initialized || (m->events && m->events->dispatching))
        return ESP_ERR_INVALID_STATE;
    if (!m->running) return delete_locks(m);
    if (m->performance_owners || m->no_sleep_owners || m->sleep_pending || m->sleep_busy) return ESP_ERR_INVALID_STATE;
    esp_err_t err=sync_locks(m,0);
    if (err!=ESP_OK) return err;
    if (m->native_configured) {
        err=configure(EG_MAX_MHZ);
        if (err!=ESP_OK) return err;
        m->native_configured=false;
    }
    err=delete_locks(m);
    if (err!=ESP_OK) return err;
    m->running=false;
    (void)eg_capabilities_set_ready(m->capabilities,EG_CAP_POWER,false);
    publish(m,EG_POWER_EVENT_STOP);
    return ESP_OK;
}
