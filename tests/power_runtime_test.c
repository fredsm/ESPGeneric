#include <assert.h>
#include "eg_power.h"
#include "esp_pm.h"
#include "eg_lifecycle.h"

static uint64_t now;
uint64_t eg_system_uptime_us(void){return now;}
static unsigned observed;
static eg_power_status_t snapshot(eg_power_t *p)
{
    eg_power_status_t s;
    assert(!eg_power_status(p,&s));
    return s;
}
static void observe(const eg_event_t *ev,void *ctx)
{
    eg_power_t *p=ctx;
    assert(ev->type==EG_EVENT_POWER_POLICY&&ev->source<=EG_POWER_EVENT_STOP);
    assert(ev->detail<=EG_POWER_PERFORMANCE&&(ev->value==0||ev->value==1));
    /* A queued notification may be stale; the current snapshot can be read. */
    (void)snapshot(p);++observed;
    assert(eg_power_set_saving(p,false)==ESP_ERR_INVALID_STATE);
    assert(eg_power_request(p,0,EG_POWER_REQUIRE_ALL)==ESP_ERR_INVALID_STATE);
    assert(eg_power_release(p,0,EG_POWER_REQUIRE_ALL)==ESP_ERR_INVALID_STATE);
    assert(eg_power_activity(p)==ESP_ERR_INVALID_STATE);
    assert(eg_power_shutdown(p)==ESP_ERR_INVALID_STATE);
}

static void policy(void)
{
    eg_power_t p={0}, duplicate={0};eg_capabilities_t caps;
    eg_event_bus_t events;eg_events_init(&events);
    eg_power_status_t s;
    now=1000;observed=0;
    assert(eg_power_status(&p,&s)==ESP_ERR_INVALID_STATE&&!s.running&&!s.policy_allows_light_sleep);
    assert(eg_power_set_saving(&p,true)==ESP_ERR_INVALID_STATE);
    assert(eg_power_init(&p,NULL,&events)==ESP_ERR_INVALID_ARG);
    assert(eg_capabilities_init(&caps,0,0,0));
    assert(eg_power_init(&p,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER|EG_CAP_CONNECTIVITY));
    assert(eg_capabilities_set_ready(&caps,EG_CAP_CONNECTIVITY,true));
    assert(!eg_power_init(&p,&caps,&events));
    assert(eg_power_init(&duplicate,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert(eg_power_init(&p,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert(caps.ready==(EG_CAP_POWER|EG_CAP_CONNECTIVITY));
    assert(eg_events_subscribe(&events,EG_EVENT_POWER_POLICY,observe,&p));
    s=snapshot(&p);
    assert(pm_created==2&&pm_configured==1&&!pm_held&&s.native_ready);
    assert(s.min_freq_mhz==pm_min&&s.max_freq_mhz==pm_max);
    assert(s.running&&s.profile==EG_POWER_NORMAL&&!s.power_saving&&!s.policy_allows_light_sleep);
    assert(s.last_activity_us==1000&&!s.idle_us&&s.clock_valid&&!events.count);
    now=2000;
    assert(!eg_power_set_saving(&p,false)&&!events.count&&snapshot(&p).idle_us==1000);
    assert(!eg_power_set_saving(&p,true));
    s=snapshot(&p);assert(s.profile==EG_POWER_SAVING&&s.policy_allows_light_sleep&&!s.idle_us);
    assert(eg_power_request(&p,EG_POWER_OWNER_LIMIT,1)==ESP_ERR_INVALID_ARG);
    assert(eg_power_request(&p,0,0)==ESP_ERR_INVALID_ARG);
    assert(eg_power_request(&p,0,4)==ESP_ERR_INVALID_ARG);
    assert(eg_power_release(&p,0,~0u)==ESP_ERR_INVALID_ARG);
    assert(!eg_power_request(&p,0,EG_POWER_REQUIRE_PERFORMANCE));
    assert(!eg_power_request(&p,15,EG_POWER_REQUIRE_ALL));
    assert(!eg_power_request(&p,23,EG_POWER_REQUIRE_ALL));
    assert(snapshot(&p).performance_owners==0x808001 && snapshot(&p).no_sleep_owners==0x808000);
    assert(!eg_power_release(&p,23,EG_POWER_REQUIRE_ALL));
    assert(!eg_power_request(&p,2,EG_POWER_REQUIRE_NO_SLEEP));
    s=snapshot(&p);
    assert(s.profile==EG_POWER_PERFORMANCE&&s.power_saving&&!s.policy_allows_light_sleep);
    assert(s.performance_owners==0x8001&&s.no_sleep_owners==0x8004);
    assert(pm_held==3&&pm_acquires==2&&s.native_locks==3);
    unsigned count=events.count;now=3000;
    assert(!eg_power_request(&p,15,EG_POWER_REQUIRE_ALL)&&events.count==count);
    assert(!eg_power_release(&p,1,EG_POWER_REQUIRE_ALL)&&events.count==count&&snapshot(&p).idle_us==1000);
    assert(eg_power_shutdown(&p)==ESP_ERR_INVALID_STATE&&snapshot(&p).running);
    assert(!eg_power_set_saving(&p,false)&&snapshot(&p).profile==EG_POWER_PERFORMANCE);
    assert(!eg_power_release(&p,0,EG_POWER_REQUIRE_PERFORMANCE));
    assert(snapshot(&p).profile==EG_POWER_PERFORMANCE&&pm_held==3);
    assert(!eg_power_release(&p,15,EG_POWER_REQUIRE_PERFORMANCE));
    s=snapshot(&p);assert(s.profile==EG_POWER_NORMAL&&!s.power_saving&&s.no_sleep_owners==0x8004);
    assert(!eg_power_set_saving(&p,true));
    s=snapshot(&p);assert(s.profile==EG_POWER_SAVING&&!s.policy_allows_light_sleep&&s.power_saving);
    assert(!eg_power_release(&p,15,EG_POWER_REQUIRE_NO_SLEEP)&&!snapshot(&p).policy_allows_light_sleep);
    assert(!eg_power_release(&p,2,EG_POWER_REQUIRE_NO_SLEEP)&&snapshot(&p).policy_allows_light_sleep);
    assert(!pm_held&&pm_releases==2);
    assert(events.dropped>0); /* loss of events cannot lose the policy */
    assert(eg_events_dispatch(&events,EG_EVENT_CAPACITY)&&observed);
    now=5000;
    assert(snapshot(&p).idle_us==2000);
    assert(!eg_power_activity(&p)&&!events.count&&!snapshot(&p).idle_us);
    now=4500;
    assert(eg_power_activity(&p)==ESP_ERR_INVALID_STATE);
    s=snapshot(&p);assert(!s.clock_valid&&!s.policy_allows_light_sleep&&!s.idle_us);
    assert(!eg_power_request(&p,3,EG_POWER_REQUIRE_PERFORMANCE));
    assert(!eg_power_release(&p,3,EG_POWER_REQUIRE_PERFORMANCE));
    assert(!snapshot(&p).policy_allows_light_sleep);
    now=6000;
    s=snapshot(&p);assert(s.clock_valid&&s.policy_allows_light_sleep&&s.idle_us==1000);
    assert(!eg_power_shutdown(&p)&&caps.ready==EG_CAP_CONNECTIVITY);
    assert(!pm_created&&!pm_held&&pm_min==pm_max);
    s=snapshot(&p);assert(!s.running&&!s.policy_allows_light_sleep&&s.profile==EG_POWER_NORMAL);
    assert(!eg_power_shutdown(&p));
    assert(eg_power_set_saving(&p,false)==ESP_ERR_INVALID_STATE);
    assert(eg_power_request(&p,0,EG_POWER_REQUIRE_NO_SLEEP)==ESP_ERR_INVALID_STATE);
    assert(eg_power_release(&p,0,EG_POWER_REQUIRE_ALL)==ESP_ERR_INVALID_STATE);
    assert(eg_power_activity(&p)==ESP_ERR_INVALID_STATE);
    assert(eg_power_init(&p,&caps,&events)==ESP_ERR_INVALID_STATE);
}

static eg_power_t lifecycle_power;
static eg_capabilities_t lifecycle_caps;
static eg_event_bus_t lifecycle_events;
static int32_t init(void){return eg_power_init(&lifecycle_power,&lifecycle_caps,&lifecycle_events);}
static int32_t stop(void)
{
    if (!lifecycle_power.initialized) return ESP_OK;
    if (!lifecycle_power.running && (lifecycle_power.cpu_lock||lifecycle_power.sleep_lock))
        return ESP_ERR_INVALID_STATE;
    return eg_power_shutdown(&lifecycle_power);
}
static void lifecycle(void)
{
    const eg_manager_t managers[]={
        {.id=0,.name="core",.flags=EG_MANAGER_REQUIRED},
        {.id=1,.name="power",.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(0),.start=init,.stop=stop}
    };
    eg_lifecycle_t r;
    eg_events_init(&lifecycle_events);
    assert(eg_capabilities_init(&lifecycle_caps,0,0,EG_CAP_POWER));
    assert(eg_lifecycle_init(&r,managers,2,&lifecycle_events));
    assert(eg_lifecycle_boot(&r,true)==EG_BOOT_SAFE&&!lifecycle_power.initialized&&!lifecycle_caps.ready);
    assert(eg_power_set_saving(&lifecycle_power,true)==ESP_ERR_INVALID_STATE);
    assert(eg_lifecycle_init(&r,managers,2,&lifecycle_events));
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_NORMAL&&lifecycle_caps.ready==EG_CAP_POWER);
    assert(!eg_power_request(&lifecycle_power,1,EG_POWER_REQUIRE_NO_SLEEP));
    assert(!eg_lifecycle_shutdown(&r)&&r.states[1]==EG_MANAGER_CLEANUP_FAILED);
    assert(r.states[0]==EG_MANAGER_RETAINED&&snapshot(&lifecycle_power).running);
    assert(!eg_power_release(&lifecycle_power,1,EG_POWER_REQUIRE_ALL));
    /* Explicit API cleanup is possible after holds release; lifecycle itself
     * does not retry a previously failed manager shutdown. */
    assert(!eg_power_shutdown(&lifecycle_power)&&!lifecycle_caps.ready);
    /* New boot context: a completely unwound init failure is degraded,
     * while failed native deletion must retain core dependencies. */
    lifecycle_power=(eg_power_t){0};
    assert(eg_lifecycle_init(&r,managers,2,&lifecycle_events));
    pm_fail_create=1;
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_DEGRADED);
    assert(r.states[1]==EG_MANAGER_FAILED&&r.states[0]==EG_MANAGER_ACTIVE&&!pm_created);
    assert(eg_lifecycle_shutdown(&r));
    lifecycle_power=(eg_power_t){0};
    assert(eg_lifecycle_init(&r,managers,2,&lifecycle_events));
    pm_fail_create=2;pm_fail_delete=1;
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_SAFE);
    assert(r.states[1]==EG_MANAGER_CLEANUP_FAILED&&r.states[0]==EG_MANAGER_RETAINED);
    assert(pm_created==1&&!lifecycle_caps.ready&&!snapshot(&lifecycle_power).native_ready);
    lifecycle_events.dispatching=true;
    assert(eg_power_shutdown(&lifecycle_power)==ESP_ERR_INVALID_STATE&&pm_created==1);
    lifecycle_events.dispatching=false;
    assert(!eg_power_shutdown(&lifecycle_power)&&!pm_created);
}

static void failures(void)
{
    eg_power_t p={0};eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER));
    pm_fail_create=1;
    assert(eg_power_init(&p,&caps,NULL)==ESP_ERR_NO_MEM&&!pm_created&&!caps.ready);
    pm_fail_create=2;
    assert(eg_power_init(&p,&caps,NULL)==ESP_ERR_NO_MEM&&!pm_created&&!caps.ready);
    pm_fail_configure=1;
    assert(eg_power_init(&p,&caps,NULL)==ESP_FAIL&&!pm_created&&!caps.ready);
    assert(!eg_power_init(&p,&caps,NULL));
    assert(!eg_power_set_saving(&p,true));
    pm_fail_acquire=2;
    assert(eg_power_request(&p,1,EG_POWER_REQUIRE_ALL)==ESP_FAIL);
    assert(!pm_held&&snapshot(&p).native_ready&&!snapshot(&p).performance_owners);
    pm_fail_acquire=2;pm_fail_release=1;
    assert(eg_power_request(&p,1,EG_POWER_REQUIRE_ALL)==ESP_FAIL);
    assert(pm_held==1&&!snapshot(&p).native_ready&&!snapshot(&p).policy_allows_light_sleep);
    assert(!eg_power_request(&p,1,EG_POWER_REQUIRE_ALL)&&pm_held==3&&snapshot(&p).native_ready);
    pm_fail_release=2;
    assert(eg_power_release(&p,1,EG_POWER_REQUIRE_ALL)==ESP_FAIL);
    assert(pm_held==3&&snapshot(&p).performance_owners==2&&snapshot(&p).native_ready);
    assert(!eg_power_release(&p,1,EG_POWER_REQUIRE_ALL)&&!pm_held);
    pm_fail_configure=1;
    assert(eg_power_shutdown(&p)==ESP_FAIL&&caps.ready&&snapshot(&p).native_ready);
    pm_fail_delete=1;
    assert(eg_power_shutdown(&p)==ESP_FAIL&&caps.ready&&!snapshot(&p).native_ready);
    assert(eg_power_set_saving(&p,false)==ESP_ERR_INVALID_STATE);
    assert(!eg_power_shutdown(&p)&&!pm_created&&!caps.ready);
}
int main(void){policy();lifecycle();failures();return 0;}
