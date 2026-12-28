#include "eg_power.h"
#include <stddef.h>
#include "eg_board.h"
#include "eg_system.h"
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "sdkconfig.h"

#if EG_POWER_EXPLICIT_SLEEP && !CONFIG_SPIRAM
#define SLEEP_ENTRY_COMPILED 1
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#define SLEEP_ENTRY_COMPILED 0
#endif

/* One owner task and one transaction. No SDK calls before admission, no
 * stored request strings, no timer object, no background task or heap. */
enum { PENDING_CLAIM=1, PENDING_TIMER=2, PENDING_EXT1=4,
       PENDING_RESTORE=8 };

static bool owner_task_ready(const eg_power_t *m)
{
    return m && m->running && m->initialized &&
        !(m->events && m->events->dispatching) && !m->sleep_busy;
}

static uint8_t wake_reason(uint8_t *gpio)
{
    *gpio=EG_POWER_WAKE_NO_GPIO;
    switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_UNDEFINED: return EG_POWER_WAKE_NONE;
    case ESP_SLEEP_WAKEUP_TIMER: return EG_POWER_WAKE_TIMER;
    case ESP_SLEEP_WAKEUP_EXT1: {
        uint64_t mask=esp_sleep_get_ext1_wakeup_status();
        /* Multiple/unknown pins are not fabricated as a single wake GPIO. */
        if (mask && !(mask&(mask-1))) {
            uint8_t bit=0;
            while (!(mask&1)) { mask>>=1; ++bit; }
            *gpio=bit;
        }
        return EG_POWER_WAKE_GPIO;
    }
    default: return EG_POWER_WAKE_OTHER;
    }
}

esp_err_t eg_power_sleep_bind(eg_power_t *m, eg_resources_t *r, unsigned owner)
{
    if (!r || owner>=EG_RESOURCE_OWNER_LIMIT) return ESP_ERR_INVALID_ARG;
    if (!owner_task_ready(m) || m->sleep_resources || m->sleep_pending)
        return ESP_ERR_INVALID_STATE;
    m->sleep_resources=r;
    m->sleep_entry_available=SLEEP_ENTRY_COMPILED;
    m->sleep_owner=(uint8_t)owner;
    m->sleep_pin=EG_POWER_WAKE_NO_GPIO;
    m->boot_wake_reason=wake_reason(&m->boot_wake_gpio);
    return ESP_OK;
}

esp_err_t eg_power_sleep_set_guard(eg_power_t *m, eg_power_sleep_guard_t guard)
{
    if (!guard) return ESP_ERR_INVALID_ARG;
    if (!owner_task_ready(m) || !m->sleep_resources || m->sleep_guard || m->sleep_pending)
        return ESP_ERR_INVALID_STATE;
    m->sleep_guard=guard;
    return ESP_OK;
}

uint16_t eg_power_sleep_blockers(const eg_power_t *m, eg_power_sleep_mode_t mode)
{
    uint16_t blocked=0;
    if (mode!=EG_POWER_LIGHT_SLEEP && mode!=EG_POWER_DEEP_SLEEP)
        return EG_POWER_BLOCK_STATE;
    if (!owner_task_ready(m) || !m->sleep_resources || !m->capabilities)
        return EG_POWER_BLOCK_STATE;
    eg_power_status_t s;
    if (eg_power_status(m,&s)!=ESP_OK || !s.native_ready)
        blocked|=EG_POWER_BLOCK_STATE;
    if (!m->sleep_entry_available) blocked|=EG_POWER_BLOCK_BACKEND;
    if (!s.clock_valid) blocked|=EG_POWER_BLOCK_CLOCK;
    if (s.performance_owners || s.no_sleep_owners) blocked|=EG_POWER_BLOCK_HOLD;
    if (mode==EG_POWER_LIGHT_SLEEP && !s.power_saving) blocked|=EG_POWER_BLOCK_POLICY;
    if (m->sleep_pending) blocked|=EG_POWER_BLOCK_CLEANUP;
    if (m->sleep_resources->count) blocked|=EG_POWER_BLOCK_RESOURCES;
    const uint32_t coordinated=EG_CAP_POWER|EG_CAP_CONNECTIVITY|EG_CAP_NETWORK|
        EG_CAP_WIFI|EG_CAP_BLE|EG_CAP_ETHERNET_MAC|EG_CAP_STORAGE|
        EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_SPI|EG_CAP_UART|EG_CAP_BATTERY;
    if ((m->capabilities->compiled & ~coordinated) ||
        (m->capabilities->compiled!=EG_CAP_POWER && !m->sleep_guard))
        blocked|=EG_POWER_BLOCK_UNCOORDINATED;
    /* Battery readiness is a completed observation, not a live resource.
     * Its manager's guard separately checks in-flight/retained operations. */
    if (!(m->capabilities->ready&EG_CAP_POWER) ||
        (m->capabilities->ready & ~(EG_CAP_POWER|EG_CAP_BATTERY)))
        blocked|=EG_POWER_BLOCK_READY;
    if (m->sleep_guard) blocked|=m->sleep_guard();
    return blocked;
}

/* Cleanup leaves each failed step pending, and keeps the GPIO claimed until
 * its wake trigger and mux/hold are restored. No global wake-source reset. */
esp_err_t eg_power_sleep_cleanup(eg_power_t *m)
{
    if (!owner_task_ready(m) || !m->sleep_resources) return ESP_ERR_INVALID_STATE;
#if SLEEP_ENTRY_COMPILED
    esp_err_t first=ESP_OK, err;
    if (m->sleep_pending&PENDING_EXT1) {
        err=esp_sleep_disable_ext1_wakeup_io(UINT64_C(1)<<m->sleep_pin);
        if (err==ESP_OK) m->sleep_pending&=~PENDING_EXT1;
        else first=err;
    }
    if (m->sleep_pending&PENDING_TIMER) {
        err=esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
        if (err==ESP_OK) m->sleep_pending&=~PENDING_TIMER;
        else if (first==ESP_OK) first=err;
    }
    if (m->sleep_pending&PENDING_RESTORE) {
        err=rtc_gpio_hold_dis((gpio_num_t)m->sleep_pin);
        if (err==ESP_OK) err=rtc_gpio_deinit((gpio_num_t)m->sleep_pin);
        if (err==ESP_OK) m->sleep_pending&=~PENDING_RESTORE;
        else if (first==ESP_OK) first=err;
    }
    if ((m->sleep_pending&PENDING_CLAIM) &&
        !(m->sleep_pending&(PENDING_EXT1|PENDING_RESTORE))) {
        const eg_resource_key_t pin={EG_RESOURCE_GPIO,m->sleep_pin};
        if (eg_resources_release(m->sleep_resources,m->sleep_owner,&pin,1)) {
            m->sleep_pending&=~PENDING_CLAIM;
            m->sleep_pin=EG_POWER_WAKE_NO_GPIO;
        } else if (first==ESP_OK) first=ESP_ERR_INVALID_STATE;
    }
    return first;
#else
    return m->sleep_pending ? ESP_ERR_INVALID_STATE : ESP_OK;
#endif
}

static esp_err_t sleep_transaction(eg_power_t *m, const eg_power_sleep_request_t *req,
                                   eg_power_sleep_result_t *out, bool automatic)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_power_sleep_result_t){.wake_gpio=EG_POWER_WAKE_NO_GPIO};
    if (!req || (req->mode!=EG_POWER_LIGHT_SLEEP && req->mode!=EG_POWER_DEEP_SLEEP) ||
        req->timer_us<EG_POWER_SLEEP_MIN_US || req->timer_us>EG_POWER_SLEEP_MAX_US)
        return out->entry_error=ESP_ERR_INVALID_ARG;
#if SLEEP_ENTRY_COMPILED
    if (eg_power_sleep_blockers(m,req->mode))
        return out->entry_error=ESP_ERR_INVALID_STATE;

    const eg_board_device_t *dev=NULL;
    if (req->wake_input) {
        dev=eg_board_find_device(req->wake_input);
        if (!dev || dev->kind!=EG_BOARD_GPIO || dev->config.gpio.output ||
            dev->config.gpio.pull!=EG_BOARD_PULL_NONE ||
            dev->config.gpio.pin>=64 || !eg_board_gpio_assignable(dev->config.gpio.pin) ||
            !esp_sleep_is_valid_wakeup_gpio((gpio_num_t)dev->config.gpio.pin))
            return out->entry_error=ESP_ERR_NOT_SUPPORTED;
        const eg_resource_key_t pin={EG_RESOURCE_GPIO,dev->config.gpio.pin};
        if (!eg_resources_claim(m->sleep_resources,m->sleep_owner,&pin,1))
            return out->entry_error=ESP_ERR_INVALID_STATE;
        m->sleep_pin=pin.index;
        m->sleep_pending|=PENDING_CLAIM;
    }

    m->sleep_busy=true;
    esp_err_t err=esp_sleep_enable_timer_wakeup(req->timer_us);
    if (err==ESP_OK) {
        m->sleep_pending|=PENDING_TIMER;
        if (dev) {
            err=esp_sleep_enable_ext1_wakeup_io(UINT64_C(1)<<m->sleep_pin,
                 dev->config.gpio.active_low ? ESP_EXT1_WAKEUP_ANY_LOW : ESP_EXT1_WAKEUP_ANY_HIGH);
            if (err==ESP_OK) m->sleep_pending|=PENDING_EXT1;
        }
    }
    bool attempted=err==ESP_OK;
    if (attempted) {
        /* EXT1 changes RTC mux/hold during entry, even if SDK rejects sleep. */
        if (dev) m->sleep_pending|=PENDING_RESTORE;
        uint64_t before=eg_system_uptime_us();
        if (req->mode==EG_POWER_LIGHT_SLEEP) {
            err=esp_light_sleep_start();
            if (err==ESP_OK) {
                uint64_t after=eg_system_uptime_us();
                out->resumed=true;
                out->elapsed_us=after>=before ? after-before : 0;
                out->wake_reason=wake_reason(&out->wake_gpio);
            }
        } else {
            /* Successful deep sleep never returns; rejection is recoverable. */
            err=esp_deep_sleep_try_to_start();
            if (err==ESP_OK) err=ESP_ERR_INVALID_STATE;
        }
    }
    m->sleep_busy=false;
    out->entry_error=err;
    out->cleanup_error=eg_power_sleep_cleanup(m);
    if (attempted) (void)eg_power_activity(m);
    m->stats.last=*out;
    m->stats.last_mode=req->mode;
    m->stats.last_automatic=automatic;
    if (m->stats.attempts<UINT16_MAX) ++m->stats.attempts;
    if (out->resumed && m->stats.resumes<UINT16_MAX) ++m->stats.resumes;
    return err!=ESP_OK ? err : out->cleanup_error;
#else
    (void)m; (void)automatic;
    return out->entry_error=ESP_ERR_INVALID_STATE;
#endif
}

esp_err_t eg_power_sleep(eg_power_t *m, const eg_power_sleep_request_t *req,
                         eg_power_sleep_result_t *out)
{
    return sleep_transaction(m,req,out,false);
}

/* Shared automatic admission calculation, also used by diagnostics. Never
 * add an extra peer operation, event, or wake source merely to inspect it. */
static uint64_t idle_window(const eg_power_t *m, const eg_power_status_t *s,
                            uint64_t due, uint8_t *blocked)
{
    uint8_t flags=0;
    if (!s->clock_valid || s->idle_us<EG_POWER_IDLE_AFTER_US)
        flags|=EG_POWER_IDLE_BLOCK_ACTIVITY;
    if (m->events && (m->events->count || m->events->dispatching))
        flags|=EG_POWER_IDLE_BLOCK_EVENTS;
    uint64_t duration=EG_POWER_IDLE_MAX_SLEEP_US;
    const uint64_t now=eg_system_uptime_us();
    if (now<s->last_activity_us+s->idle_us)
        flags|=EG_POWER_IDLE_BLOCK_ACTIVITY;
    if (due!=EG_POWER_NO_DEADLINE) {
        if (due<=now || due-now<EG_POWER_SLEEP_MIN_US+EG_POWER_IDLE_WAKE_MARGIN_US)
            flags|=EG_POWER_IDLE_BLOCK_DEADLINE;
        else {
            const uint64_t window=due-now-EG_POWER_IDLE_WAKE_MARGIN_US;
            if (window<duration) duration=window;
        }
    }
    *blocked=flags;
    return flags ? 0 : duration;
}

esp_err_t eg_power_diagnostics(const eg_power_t *m, uint64_t due, eg_power_diag_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_power_diag_t){0};
    esp_err_t err=eg_power_status(m,&out->status);
    if (err!=ESP_OK) return err;
    out->sleep=m->stats;
    if (!out->sleep.attempts) out->sleep.last.wake_gpio=EG_POWER_WAKE_NO_GPIO;
    out->light_blockers=eg_power_sleep_blockers(m,EG_POWER_LIGHT_SLEEP);
    out->deep_blockers=eg_power_sleep_blockers(m,EG_POWER_DEEP_SLEEP);
    uint64_t window=idle_window(m,&out->status,due,&out->idle_blockers);
    if (!out->light_blockers && out->status.policy_allows_light_sleep)
        out->idle_timer_us=window;
    return ESP_OK;
}

/* The owner calls this at a genuine idle boundary. */
esp_err_t eg_power_idle_step(eg_power_t *m, uint64_t due, eg_power_idle_result_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_power_idle_result_t){.sleep={.wake_gpio=EG_POWER_WAKE_NO_GPIO}};
    if (!owner_task_ready(m)) return ESP_ERR_INVALID_STATE;
#if SLEEP_ENTRY_COMPILED
    eg_power_status_t s;
    if (eg_power_status(m,&s)!=ESP_OK || !s.policy_allows_light_sleep ||
        eg_power_sleep_blockers(m,EG_POWER_LIGHT_SLEEP)) return ESP_OK;
    uint8_t blocked;
    const uint64_t duration=idle_window(m,&s,due,&blocked);
    if (!duration) return ESP_OK;
    const eg_power_sleep_request_t request={.mode=EG_POWER_LIGHT_SLEEP,.timer_us=duration};
    out->timer_us=duration;
    const esp_err_t err=sleep_transaction(m,&request,&out->sleep,true);
    (void)eg_power_activity(m);
    return err;
#else
    (void)due;
    return ESP_OK;
#endif
}


/* Current firmware has no tool dispatcher or async application scheduling.
 * Reuse the existing boot task ONLY when the user enabled Power Saving.
 * Never retain a task to poll permanent inhibitors or retry a failed entry. */
esp_err_t eg_power_run_idle(eg_power_t *m)
{
#if SLEEP_ENTRY_COMPILED
    if (!owner_task_ready(m)) return ESP_ERR_INVALID_STATE;
    if (!m->power_saving || !m->sleep_guard || eg_power_sleep_blockers(m,EG_POWER_LIGHT_SLEEP)) return ESP_OK;
    (void)eg_power_activity(m); /* startup work just completed */
    for (;;) {
        if (m->events && m->events->count) {
            (void)eg_events_dispatch(m->events,EG_EVENT_CAPACITY);
            (void)eg_power_activity(m);
            if (m->events->count) return ESP_OK;
        }
        if (eg_power_sleep_blockers(m,EG_POWER_LIGHT_SLEEP)) return ESP_OK;
        /* This boot-only task owns its unused notification slot; reuse the
         * SDK's existing notification wait primitive instead of linking
         * another RTOS delay path. Unexpected notification ends this loop:
         * never sleep through a signal. The future dispatcher owns its wait. */
        if (ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(EG_POWER_IDLE_AFTER_US/1000)+1))
            return ESP_OK;
        const int64_t alarm=esp_timer_get_next_alarm();
        const uint64_t due=alarm>0 ? (uint64_t)alarm : 0;
        eg_power_idle_result_t out;
        esp_err_t err=eg_power_idle_step(m,due,&out);
        if (err!=ESP_OK) return err;
    }
#else
    (void)m;
    return ESP_OK;
#endif
}
