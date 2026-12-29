#include <assert.h>
#include <string.h>
#include "eg_power.h"
#include "eg_board.h"
#include "esp_sleep.h"
#include "freertos/task.h"
#include "esp_timer.h"

static uint64_t now=1000, timer, ext1, wake_mask;
static unsigned light_calls, deep_calls, pin_restores, hold_releases;
static unsigned faults;
static uint64_t early_wake_us, clock_rewind_on_setup, clock_rewind_on_wake, guard_advance;
static unsigned guard_calls;
static uint16_t peer_blocks;
static int64_t next_alarm=INT64_MAX;
static unsigned delays, stop_after_delays;
int64_t esp_timer_get_next_alarm(void){return next_alarm;}
void vTaskDelay(TickType_t ticks)
{
    assert(ticks>0);++delays;now+=(uint64_t)ticks*1000;
    if (stop_after_delays && delays>=stop_after_delays) peer_blocks=EG_POWER_BLOCK_NETWORK;
}
static uint16_t guard(void){++guard_calls;now+=guard_advance;guard_advance=0;return peer_blocks;}
enum { FAIL_TIMER=1, FAIL_EXT1=2, FAIL_ENTRY=4, FAIL_TIMER_CLEANUP=8,
       FAIL_EXT1_CLEANUP=16, FAIL_HOLD=32, FAIL_MUX=64 };
static esp_sleep_wakeup_cause_t cause;
static esp_sleep_ext1_wakeup_mode_t trigger;
static eg_power_t *in_sleep;
static eg_board_device_t device={.id="input",.kind=EG_BOARD_GPIO,
    .config.gpio={.pin=4,.pull=EG_BOARD_PULL_NONE,.active_low=true}};
static bool assignable=true, rtc_valid=true;
uint64_t eg_system_uptime_us(void){return now;}
const eg_board_device_t *eg_board_find_device(const char *id)
{return id&&!strcmp(id,"input") ? &device : NULL;}
bool eg_board_gpio_assignable(unsigned pin){return assignable&&pin==device.config.gpio.pin;}
bool esp_sleep_is_valid_wakeup_gpio(gpio_num_t pin){return rtc_valid&&(unsigned)pin==device.config.gpio.pin;}
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t time)
{assert(!timer);if(faults&FAIL_TIMER)return ESP_FAIL;timer=time;now-=clock_rewind_on_setup;return ESP_OK;}
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t source)
{assert(source==ESP_SLEEP_WAKEUP_TIMER&&timer);
 assert(eg_power_sleep_cleanup(in_sleep)==ESP_ERR_INVALID_STATE);
 assert(eg_power_set_saving(in_sleep,false)==ESP_ERR_INVALID_STATE);
 assert(eg_power_shutdown(in_sleep)==ESP_ERR_INVALID_STATE);
 if(faults&FAIL_TIMER_CLEANUP)return ESP_FAIL;
 timer=0;return ESP_OK;}
esp_err_t esp_sleep_enable_ext1_wakeup_io(uint64_t mask,esp_sleep_ext1_wakeup_mode_t mode)
{assert(!ext1&&timer&&mask==(UINT64_C(1)<<device.config.gpio.pin));if(faults&FAIL_EXT1)return ESP_FAIL;ext1=mask;trigger=mode;return ESP_OK;}
esp_err_t esp_sleep_disable_ext1_wakeup_io(uint64_t mask)
{assert(ext1==mask);if(faults&FAIL_EXT1_CLEANUP)return ESP_FAIL;ext1=0;return ESP_OK;}
esp_err_t rtc_gpio_hold_dis(gpio_num_t pin)
{assert((unsigned)pin==device.config.gpio.pin);if(faults&FAIL_HOLD)return ESP_FAIL;++hold_releases;return ESP_OK;}
esp_err_t rtc_gpio_deinit(gpio_num_t pin)
{assert((unsigned)pin==device.config.gpio.pin);if(faults&FAIL_MUX)return ESP_FAIL;++pin_restores;return ESP_OK;}
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause(void){return cause;}
uint64_t esp_sleep_get_ext1_wakeup_status(void){return wake_mask;}
esp_err_t esp_light_sleep_start(void)
{
    ++light_calls;assert(timer&&in_sleep);
    /* No reentrant caller can mutate policy or clean up a live transaction. */
    assert(eg_power_set_saving(in_sleep,false)==ESP_ERR_INVALID_STATE);
    assert(eg_power_sleep_cleanup(in_sleep)==ESP_ERR_INVALID_STATE);
    assert(eg_power_shutdown(in_sleep)==ESP_ERR_INVALID_STATE);
    if(faults&FAIL_ENTRY)return ESP_FAIL;
    if (clock_rewind_on_wake) now-=clock_rewind_on_wake;
    else now+=early_wake_us ? early_wake_us : timer;
    return ESP_OK;
}
esp_err_t esp_deep_sleep_try_to_start(void)
{++deep_calls;assert(timer);return ESP_FAIL;} /* successful deep sleep never returns */

static eg_power_status_t status(eg_power_t *m)
{eg_power_status_t s;assert(!eg_power_status(m,&s));return s;}

int main(void)
{
    eg_power_t p={0};eg_capabilities_t caps;eg_event_bus_t ev;eg_resources_t r;
    eg_resource_policy_t policy={.gpio=UINT64_C(1)<<4};
    eg_resources_init(&r,&policy);eg_events_init(&ev);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER));
    eg_power_sleep_request_t q={.timer_us=EG_POWER_SLEEP_MIN_US};
    eg_power_sleep_result_t out;
    eg_power_idle_result_t idle;
    eg_power_diag_t diag;
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)==ESP_ERR_INVALID_STATE);
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,NULL)==ESP_ERR_INVALID_ARG);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    assert(eg_power_sleep_bind(&p,&r,1)==ESP_ERR_INVALID_STATE);
    assert(eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag)==ESP_ERR_INVALID_STATE);
    assert(eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,NULL)==ESP_ERR_INVALID_ARG);
    assert(!eg_power_init(&p,&caps,&ev));in_sleep=&p;
    cause=ESP_SLEEP_WAKEUP_EXT1;wake_mask=UINT64_C(1)<<4;
    assert(eg_power_sleep_bind(&p,&r,EG_RESOURCE_OWNER_LIMIT)==ESP_ERR_INVALID_ARG);
    assert(!eg_power_sleep_bind(&p,&r,1));
    assert(eg_power_sleep_bind(&p,&r,1)==ESP_ERR_INVALID_STATE);
    assert(status(&p).sleep_bound&&status(&p).boot_wake_reason==EG_POWER_WAKE_GPIO&&status(&p).boot_wake_gpio==4);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE); /* Normal */
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag));
    assert(diag.light_blockers&EG_POWER_BLOCK_POLICY);
    assert(!diag.sleep.attempts&&!diag.idle_timer_us&&diag.sleep.last.wake_gpio==EG_POWER_WAKE_NO_GPIO);
    now+=EG_POWER_IDLE_AFTER_US;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    now=1000;
    assert(!eg_power_set_saving(&p,true));
    caps.compiled|=EG_CAP_STORAGE;
    assert(eg_power_sleep_blockers(&p,q.mode)&EG_POWER_BLOCK_UNCOORDINATED);
    caps.compiled=EG_CAP_POWER;
    assert(eg_power_sleep_set_guard(&p,NULL)==ESP_ERR_INVALID_ARG);
    peer_blocks=EG_POWER_BLOCK_LIFECYCLE;
    assert(!eg_power_sleep_set_guard(&p,guard));
    assert(eg_power_sleep_set_guard(&p,guard)==ESP_ERR_INVALID_STATE);
    assert(eg_power_sleep_blockers(&p,q.mode)&EG_POWER_BLOCK_LIFECYCLE);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    peer_blocks=0;
#if !EG_POWER_EXPLICIT_SLEEP || CONFIG_SPIRAM
    assert(!status(&p).sleep_entry_available);
    assert(eg_power_sleep_blockers(&p,q.mode)&EG_POWER_BLOCK_BACKEND);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    q.mode=EG_POWER_DEEP_SLEEP;
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    now+=EG_POWER_IDLE_AFTER_US;
    (void)eg_events_dispatch(&ev,EG_EVENT_CAPACITY);
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    assert(!eg_power_run_idle(&p)&&!delays);
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag));
    assert(diag.light_blockers&EG_POWER_BLOCK_BACKEND);
    assert(!diag.sleep.attempts&&!diag.idle_timer_us);
    assert(!light_calls&&!deep_calls&&!timer&&!ext1&&!r.count);
    assert(!eg_power_sleep_cleanup(&p));
    assert(!eg_power_shutdown(&p)&&!caps.ready);
    return 0;
#else
    assert(status(&p).sleep_entry_available);
    q.timer_us=0;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_ARG);
    q.timer_us=EG_POWER_SLEEP_MAX_US+1;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_ARG);
    q.timer_us=EG_POWER_SLEEP_MIN_US;q.mode=(eg_power_sleep_mode_t)99;
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_ARG);q.mode=EG_POWER_LIGHT_SLEEP;
    assert(eg_power_sleep(&p,&q,NULL)==ESP_ERR_INVALID_ARG);
    ev.dispatching=true;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);ev.dispatching=false;
    assert(!eg_power_request(&p,0,EG_POWER_REQUIRE_PERFORMANCE));
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    assert(!eg_power_release(&p,0,EG_POWER_REQUIRE_ALL));
    assert(!eg_power_request(&p,0,EG_POWER_REQUIRE_NO_SLEEP));
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    assert(!eg_power_release(&p,0,EG_POWER_REQUIRE_ALL));
    caps.compiled|=EG_CAP_STORAGE|EG_CAP_NETWORK|EG_CAP_CONNECTIVITY|EG_CAP_GPIO;
    peer_blocks=EG_POWER_BLOCK_STORAGE|EG_POWER_BLOCK_NETWORK|EG_POWER_BLOCK_CONNECTIVITY;
    assert(eg_power_sleep_blockers(&p,q.mode)==peer_blocks);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    q.mode=EG_POWER_DEEP_SLEEP;
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    q.mode=EG_POWER_LIGHT_SLEEP;
    peer_blocks=0;caps.ready|=EG_CAP_STORAGE;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_READY);
    caps.ready=EG_CAP_POWER;
    caps.compiled|=EG_CAP_DIAGNOSTICS;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_UNCOORDINATED);
    caps.compiled&=~EG_CAP_DIAGNOSTICS;
    caps.compiled|=EG_CAP_DISPLAY|EG_CAP_TOUCH;
#ifdef EG_POWER_PRESENTATION_COORDINATED
    assert(!eg_power_sleep_blockers(&p,q.mode));
    peer_blocks=EG_POWER_BLOCK_PRESENTATION;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_PRESENTATION);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    peer_blocks=0;caps.ready|=EG_CAP_DISPLAY|EG_CAP_TOUCH;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_READY);
    caps.ready=EG_CAP_POWER;
    caps.compiled|=EG_CAP_INPUT;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_UNCOORDINATED);
    caps.compiled&=~EG_CAP_INPUT;
#else
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_UNCOORDINATED);
#endif
    caps.compiled&=~(EG_CAP_DISPLAY|EG_CAP_TOUCH);
    caps.compiled|=EG_CAP_TOOLS;caps.ready|=EG_CAP_TOOLS;
#ifdef EG_POWER_TOOLS_COORDINATED
    assert(!eg_power_sleep_blockers(&p,q.mode));
    peer_blocks=EG_POWER_BLOCK_TOOLS;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_TOOLS);
    q.mode=EG_POWER_DEEP_SLEEP;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_TOOLS);
    q.mode=EG_POWER_LIGHT_SLEEP;
    peer_blocks=0;
#else
    assert(eg_power_sleep_blockers(&p,q.mode)==(EG_POWER_BLOCK_UNCOORDINATED|EG_POWER_BLOCK_READY));
#endif
    caps.compiled&=~EG_CAP_TOOLS;caps.ready&=~EG_CAP_TOOLS;
    caps.compiled|=EG_CAP_PERIPHERALS;caps.ready|=EG_CAP_PERIPHERALS;
#ifdef EG_POWER_PERIPHERALS_COORDINATED
    assert(!eg_power_sleep_blockers(&p,q.mode));
    peer_blocks=EG_POWER_BLOCK_RESOURCES; /* live conversion or quarantined peer */
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_RESOURCES);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    q.mode=EG_POWER_DEEP_SLEEP;
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    q.mode=EG_POWER_LIGHT_SLEEP;peer_blocks=0;
#else
    assert(eg_power_sleep_blockers(&p,q.mode)==(EG_POWER_BLOCK_UNCOORDINATED|EG_POWER_BLOCK_READY));
#endif
    caps.compiled&=~EG_CAP_PERIPHERALS;caps.ready&=~EG_CAP_PERIPHERALS;
    caps.compiled|=EG_CAP_BATTERY;caps.ready|=EG_CAP_BATTERY;
    assert(!eg_power_sleep_blockers(&p,q.mode));
    peer_blocks=EG_POWER_BLOCK_BATTERY;
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_BATTERY);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    peer_blocks=0;
    assert(!eg_power_sleep_blockers(&p,q.mode));
    const eg_resource_key_t pin={EG_RESOURCE_GPIO,4};
    assert(eg_resources_claim(&r,2,&pin,1));
    assert(eg_power_sleep_blockers(&p,q.mode)==EG_POWER_BLOCK_RESOURCES);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    assert(eg_resources_release(&r,2,&pin,1));
    now=999;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);now=2000;
    assert(!light_calls&&!deep_calls&&!timer&&!ext1&&!r.count);
    cause=ESP_SLEEP_WAKEUP_TIMER;
    assert(!eg_power_sleep(&p,&q,&out)&&out.resumed&&out.elapsed_valid&&out.elapsed_us==q.timer_us);
    assert(out.wake_reason==EG_POWER_WAKE_TIMER&&out.wake_gpio==EG_POWER_WAKE_NO_GPIO);
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag));
    assert(diag.sleep.attempts==1&&diag.sleep.resumes==1&&!diag.sleep.last_automatic);
    assert(diag.sleep.last.wake_reason==EG_POWER_WAKE_TIMER&&diag.sleep.last.elapsed_us==q.timer_us);
    assert(diag.idle_blockers&EG_POWER_IDLE_BLOCK_ACTIVITY);
    assert(status(&p).boot_wake_reason==EG_POWER_WAKE_GPIO&&!status(&p).idle_us);
    assert(!timer&&!ext1&&light_calls==1);
    q.wake_input="unknown";assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_NOT_SUPPORTED);
    q.wake_input="input";
    device.config.gpio.output=true;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_NOT_SUPPORTED);
    device.config.gpio.output=false;device.config.gpio.pull=EG_BOARD_PULL_UP;
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_NOT_SUPPORTED);device.config.gpio.pull=EG_BOARD_PULL_NONE;
    assignable=false;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_NOT_SUPPORTED);assignable=true;
    rtc_valid=false;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_NOT_SUPPORTED);rtc_valid=true;
    r.policy.gpio=0;assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);r.policy=policy;
    assert(light_calls==1&&!timer&&!ext1&&!r.count);
    cause=ESP_SLEEP_WAKEUP_EXT1;
    assert(!eg_power_sleep(&p,&q,&out)&&out.wake_reason==EG_POWER_WAKE_GPIO&&out.wake_gpio==4);
    assert(trigger==ESP_EXT1_WAKEUP_ANY_LOW&&!r.count&&!timer&&!ext1&&pin_restores==1&&hold_releases==1);
    device.config.gpio.active_low=false;wake_mask=3;
    assert(!eg_power_sleep(&p,&q,&out)&&out.wake_gpio==EG_POWER_WAKE_NO_GPIO&&trigger==ESP_EXT1_WAKEUP_ANY_HIGH);
    faults=FAIL_TIMER;assert(eg_power_sleep(&p,&q,&out)==ESP_FAIL&&!r.count&&!timer&&!ext1);
    faults=FAIL_EXT1;assert(eg_power_sleep(&p,&q,&out)==ESP_FAIL&&!r.count&&!timer&&!ext1);
    faults=FAIL_ENTRY;assert(eg_power_sleep(&p,&q,&out)==ESP_FAIL&&!out.resumed&&!r.count&&!timer&&!ext1);
    faults=FAIL_EXT1_CLEANUP|FAIL_MUX|FAIL_TIMER_CLEANUP;
    assert(eg_power_sleep(&p,&q,&out)==ESP_FAIL&&out.resumed&&!out.entry_error&&out.cleanup_error);
    assert(status(&p).sleep_cleanup_pending&&!status(&p).policy_allows_light_sleep&&r.count==1);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    assert(eg_power_shutdown(&p)==ESP_ERR_INVALID_STATE);
    assert(eg_resources_owner(&r,pin)==1);
    faults=FAIL_HOLD;assert(eg_power_sleep_cleanup(&p)==ESP_FAIL&&!timer&&!ext1&&r.count==1);
    faults=0;assert(!eg_power_sleep_cleanup(&p)&&!r.count&&!status(&p).sleep_cleanup_pending);
    assert(!eg_power_sleep_cleanup(&p));
    /* Cooperative idle admission: no sleep before inactivity, with queued
     * work, due deadlines, inhibitors, peer activity, or invalid time. */
    assert(!eg_power_activity(&p));
    (void)eg_events_dispatch(&ev,EG_EVENT_CAPACITY);
    unsigned entries=light_calls;
    now+=EG_POWER_IDLE_AFTER_US-1;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    ++now;
    assert(eg_events_post(&ev,(eg_event_t){EG_EVENT_BOOT_COMPLETE,0,0,0}));
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    (void)eg_events_dispatch(&ev,EG_EVENT_CAPACITY);
    ev.dispatching=true;
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)==ESP_ERR_INVALID_STATE);
    ev.dispatching=false;
    unsigned checks=guard_calls;
    assert(!eg_power_diagnostics(&p,now,&diag)&&diag.idle_blockers==EG_POWER_IDLE_BLOCK_DEADLINE&&!diag.idle_timer_us);
    assert(guard_calls==checks+1&&diag.deep_blockers==(diag.light_blockers&~EG_POWER_BLOCK_POLICY));
    assert(!eg_power_idle_step(&p,now,&idle)&&!idle.timer_us);
    assert(!eg_power_idle_step(&p,now-1,&idle)&&!idle.timer_us);
    assert(!eg_power_idle_step(&p,now+EG_POWER_SLEEP_MIN_US+EG_POWER_IDLE_WAKE_MARGIN_US-1,&idle)&&!idle.timer_us);
    peer_blocks=EG_POWER_BLOCK_NETWORK;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    peer_blocks=0;
    assert(eg_resources_claim(&r,2,&pin,1));
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    assert(eg_resources_release(&r,2,&pin,1));
    assert(!eg_power_request(&p,2,EG_POWER_REQUIRE_PERFORMANCE|EG_POWER_REQUIRE_NO_SLEEP));
    now+=EG_POWER_IDLE_AFTER_US;
    (void)eg_events_dispatch(&ev,EG_EVENT_CAPACITY);
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    assert(!eg_power_release(&p,2,EG_POWER_REQUIRE_ALL));
    (void)eg_events_dispatch(&ev,EG_EVENT_CAPACITY);
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    --now;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    now+=EG_POWER_IDLE_AFTER_US+1;
    assert(light_calls==entries&&!deep_calls);
    cause=ESP_SLEEP_WAKEUP_TIMER;
    uint64_t deadline=now+EG_POWER_SLEEP_MIN_US+EG_POWER_IDLE_WAKE_MARGIN_US;
    /* Time spent in a pure peer check consumes the deadline window. No
     * stale pre-check timer, double guard walk, or history overwrite. */
    checks=guard_calls;guard_advance=1;
    assert(!eg_power_idle_step(&p,deadline,&idle)&&!idle.timer_us&&light_calls==entries);
    assert(guard_calls==checks+1&&!timer);
    deadline=now+EG_POWER_SLEEP_MIN_US+EG_POWER_IDLE_WAKE_MARGIN_US;
    checks=guard_calls;
    assert(!eg_power_idle_step(&p,deadline,&idle)&&idle.timer_us==EG_POWER_SLEEP_MIN_US);
    assert(idle.sleep.resumed&&idle.sleep.elapsed_valid&&idle.sleep.wake_reason==EG_POWER_WAKE_TIMER&&now<deadline);
    assert(guard_calls==checks+1);
    assert(!timer&&!r.count&&light_calls==++entries);
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag)&&diag.sleep.last_automatic&&diag.sleep.last.resumed);
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    now+=EG_POWER_IDLE_AFTER_US;
    early_wake_us=1234;cause=ESP_SLEEP_WAKEUP_UNDEFINED;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle));
    assert(idle.timer_us==EG_POWER_IDLE_MAX_SLEEP_US&&idle.sleep.elapsed_us==early_wake_us&&idle.sleep.resumed);
    assert(light_calls==++entries&&!status(&p).idle_us);
    early_wake_us=0;
    now+=EG_POWER_IDLE_AFTER_US;
    faults=FAIL_TIMER;
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)==ESP_FAIL&&idle.timer_us);
    assert(!idle.sleep.resumed&&!timer&&light_calls==entries);
    faults=0;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    now+=EG_POWER_IDLE_AFTER_US;
    faults=FAIL_ENTRY;
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)==ESP_FAIL&&idle.timer_us);
    assert(light_calls==++entries&&!idle.sleep.resumed&&!timer);
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    now+=EG_POWER_IDLE_AFTER_US;
    faults=FAIL_TIMER_CLEANUP;
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)==ESP_FAIL&&idle.sleep.resumed);
    assert(light_calls==++entries&&status(&p).sleep_cleanup_pending);
    now+=EG_POWER_IDLE_AFTER_US;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    faults=0;
    assert(!eg_power_sleep_cleanup(&p));
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag));
    assert(diag.sleep.last.cleanup_error==ESP_FAIL&&diag.sleep.last.resumed&&!diag.status.sleep_cleanup_pending);
    /* Clock regression between admission and entry must unwind timer
     * without calling SDK sleep. Regression on wake preserves the pre-entry
     * floor even when the old activity timestamp was much earlier. */
    now+=EG_POWER_IDLE_AFTER_US;
    uint64_t floor=now;
    clock_rewind_on_setup=1;
    assert(eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)==ESP_ERR_INVALID_STATE);
    assert(idle.timer_us&&!idle.sleep.resumed&&!timer&&light_calls==entries);
    assert(!status(&p).clock_valid&&status(&p).last_activity_us==floor);
    clock_rewind_on_setup=0;now=floor+EG_POWER_IDLE_AFTER_US;
    floor=now;clock_rewind_on_wake=1;
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle));
    assert(idle.sleep.resumed&&!idle.sleep.elapsed_valid&&!idle.sleep.elapsed_us&&light_calls==++entries);
    assert(!status(&p).clock_valid&&status(&p).last_activity_us==floor);
    assert(!eg_power_idle_step(&p,EG_POWER_NO_DEADLINE,&idle)&&!idle.timer_us);
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag)&&!diag.sleep.last.elapsed_valid);
    clock_rewind_on_wake=0;now=floor+1;
    /* Current boot owner loop: only while ON and guards clear; first wait
     * then one automatic sleep, then new peer inhibition exits without spin. */
    stop_after_delays=2;
    assert(!eg_power_run_idle(&p)&&delays==2&&light_calls==++entries);
    peer_blocks=0;
    next_alarm=(int64_t)(now+EG_POWER_IDLE_AFTER_US+10000);
    stop_after_delays=delays+2;
    assert(!eg_power_run_idle(&p)&&delays==4&&light_calls==entries);
    peer_blocks=0;stop_after_delays=0;next_alarm=INT64_MAX;
    faults=FAIL_TIMER;
    assert(eg_power_run_idle(&p)==ESP_FAIL&&delays==5&&light_calls==entries);
    faults=0;
    assert(!eg_power_set_saving(&p,false));
    assert(!eg_power_run_idle(&p)&&delays==5);
    assert(!eg_power_set_saving(&p,true));
    (void)eg_events_dispatch(&ev,EG_EVENT_CAPACITY);
    /* Saturating boot-local counters never wrap. */
    p.stats.attempts=UINT16_MAX;p.stats.resumes=UINT16_MAX;
    /* Near timestamp limit, duration calculation must not wrap. */
    now=UINT64_MAX-200000;
    assert(!eg_power_idle_step(&p,UINT64_MAX-1,&idle));
    assert(idle.timer_us==200000-1-EG_POWER_IDLE_WAKE_MARGIN_US&&light_calls==++entries);
    assert(now<UINT64_MAX-1&&!deep_calls);
    assert(!eg_power_diagnostics(&p,EG_POWER_NO_DEADLINE,&diag));
    assert(diag.sleep.attempts==UINT16_MAX&&diag.sleep.resumes==UINT16_MAX);
    q.mode=EG_POWER_DEEP_SLEEP;
    assert(!eg_power_set_saving(&p,false)); /* deliberate deep sleep also permitted in Normal */
    assert(eg_power_sleep(&p,&q,&out)==ESP_FAIL&&!out.resumed&&deep_calls==1&&!timer&&!ext1&&!r.count);
    assert(!eg_power_shutdown(&p)&&caps.ready==EG_CAP_BATTERY);
    assert(eg_power_sleep(&p,&q,&out)==ESP_ERR_INVALID_STATE);
    return 0;
#endif
}
