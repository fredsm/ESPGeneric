#include <assert.h>
#include <stdio.h>
#include "eg_lifecycle.h"

static unsigned seen, typed;
static int32_t values[32];
static void receive(const eg_event_t *e, void *ctx)
{
    (void)ctx;
    values[seen++] = e->value;
}
static void filtered(const eg_event_t *e, void *ctx)
{
    (void)e;
    (void)ctx;
    ++typed;
}
static void repost(const eg_event_t *e, void *ctx)
{
    eg_event_bus_t *b = ctx;
    assert(eg_events_dispatch(b, 1) == 0);
    assert(!eg_events_unsubscribe(b, 7, repost, ctx));
    assert(!eg_events_subscribe(b, 8, filtered, NULL));
    assert(eg_events_post(b, *e));
}
static void test_events(void)
{
    eg_event_bus_t b;
    eg_events_init(&b);
    assert(!eg_events_post(&b, (eg_event_t){0}));
    assert(eg_events_subscribe(&b, EG_EVENT_ANY, receive, NULL));
    assert(eg_events_subscribe(&b, 2, filtered, NULL));
    assert(!eg_events_subscribe(&b, 2, filtered, NULL));
    assert(eg_events_subscribe(&b, 3, filtered, NULL));
    assert(eg_events_subscribe(&b, 4, filtered, NULL));
    assert(!eg_events_subscribe(&b, 5, filtered, NULL));
    for (unsigned i = 0; i < EG_EVENT_CAPACITY; ++i)
        assert(eg_events_post(&b, (eg_event_t){2, 0, 0, (int32_t)i}));
    assert(!eg_events_post(&b, (eg_event_t){2, 0, 0, 99}));
    assert(b.dropped == 1);
    b.dropped = UINT32_MAX;
    assert(!eg_events_post(&b, (eg_event_t){2, 0, 0, 99}));
    assert(b.dropped == UINT32_MAX);
    assert(eg_events_dispatch(&b, 0) == 0);
    assert(eg_events_dispatch(&b, 3) == 3);
    assert(eg_events_post(&b, (eg_event_t){3, 0, 0, 8}));
    assert(eg_events_dispatch(&b, 20) == 6);
    assert(seen == 9 && typed == 9);
    for (unsigned i = 0; i < seen; ++i) assert(values[i] == (int32_t)i);
    assert(eg_events_unsubscribe(&b, EG_EVENT_ANY, receive, NULL));
    assert(!eg_events_unsubscribe(&b, EG_EVENT_ANY, receive, NULL));
    eg_events_init(&b);
    assert(eg_events_subscribe(&b, 7, repost, &b));
    assert(eg_events_post(&b, (eg_event_t){7, 0, 0, 0}));
    assert(eg_events_dispatch(&b, 3) == 3 && b.count == 1);
}

static unsigned trace[32], calls;
static int32_t init0(void) { trace[calls++] = 10; return 0; }
static int32_t init1(void) { trace[calls++] = 11; return 0; }
static int32_t init2(void) { trace[calls++] = 12; return 0; }
static int32_t init3(void) { trace[calls++] = 13; return 0; }
static int32_t fail(void) { trace[calls++] = 90; return -7; }
static int32_t stop0(void) { trace[calls++] = 20; return 0; }
static int32_t stop1(void) { trace[calls++] = 21; return 0; }
static int32_t stop2(void) { trace[calls++] = 22; return 0; }
static int32_t badstop(void) { trace[calls++] = 91; return -8; }

static const eg_manager_t good[] = {
    {.name="optional", .id=2, .flags=EG_MANAGER_BOOT, .dependencies=EG_MANAGER_BIT(1),
     .init=init2, .stop=stop2},
    {.name="dependent", .id=1, .flags=EG_MANAGER_REQUIRED, .dependencies=EG_MANAGER_BIT(0),
     .init=init1, .stop=stop1},
    {.name="root", .id=0, .flags=EG_MANAGER_REQUIRED, .init=init0, .stop=stop0},
    {.name="disabled", .id=3, .init=init3},
};
static void test_lifecycle(void)
{
    eg_lifecycle_t r;
    eg_event_bus_t b;
    eg_events_init(&b);
    seen = 0;
    assert(eg_events_subscribe(&b, EG_EVENT_ANY, receive, NULL));
    assert(eg_lifecycle_init(&r, good, 4, &b));
    calls = 0;
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_NORMAL);
    assert(calls == 3 && trace[0] == 10 && trace[1] == 11 && trace[2] == 12);
    assert(seen == 4 && r.states[3] == EG_MANAGER_IDLE);
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_NORMAL && calls == 3);
    assert(eg_lifecycle_shutdown(&r));
    assert(calls == 6 && trace[3] == 22 && trace[4] == 21 && trace[5] == 20);
    assert(eg_lifecycle_shutdown(&r) && calls == 6);
    calls = 0;
    assert(eg_lifecycle_init(&r, good, 4, NULL));
    assert(eg_lifecycle_boot(&r, true) == EG_BOOT_SAFE);
    assert(calls == 2 && r.states[2] == EG_MANAGER_IDLE);
    assert(eg_lifecycle_shutdown(&r));
}
static void test_failures(void)
{
    eg_lifecycle_t r;
    eg_manager_t m[4];
    for (unsigned i=0; i<4; ++i) m[i]=good[i];
    m[1].init = fail;
    calls = 0;
    assert(eg_lifecycle_init(&r, m, 4, NULL));
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_SAFE);
    assert(calls == 3 && trace[2] == 20 && r.states[0] == EG_MANAGER_STOPPED);
    assert(r.states[1] == EG_MANAGER_FAILED && r.errors[1] == -7);
    assert(r.states[2] == EG_MANAGER_IDLE);
    m[1] = good[1];
    m[0].init = fail;
    m[3].flags = EG_MANAGER_BOOT;
    m[3].dependencies = EG_MANAGER_BIT(2);
    calls = 0;
    assert(eg_lifecycle_init(&r, m, 4, NULL));
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_DEGRADED);
    assert(r.states[2] == EG_MANAGER_FAILED && r.states[3] == EG_MANAGER_BLOCKED);
    m[3].dependencies = 0;
    m[0].init = init2;
    m[0].start = fail;
    calls = 0;
    assert(eg_lifecycle_init(&r, m, 4, NULL));
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_DEGRADED);
    assert(calls == 6 && trace[4] == 22 && trace[5] == 13);
    assert(r.states[3] == EG_MANAGER_ACTIVE);
    m[0].stop = badstop;
    calls = 0;
    assert(eg_lifecycle_init(&r, m, 4, NULL));
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_SAFE);
    assert(r.states[2] == EG_MANAGER_CLEANUP_FAILED && r.errors[2] == -8);
    assert(calls == 5 && r.states[1] == EG_MANAGER_RETAINED && r.states[0] == EG_MANAGER_RETAINED);
    assert(!eg_lifecycle_shutdown(&r) && calls == 5);
}
static void test_shutdown_failure(void)
{
    eg_lifecycle_t r;
    eg_manager_t m[4];
    for (unsigned i=0; i<4; ++i) m[i]=good[i];
    m[0].stop = badstop;
    m[3].flags = EG_MANAGER_BOOT;
    m[3].stop = stop2;
    calls = 0;
    assert(eg_lifecycle_init(&r, m, 4, NULL));
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_NORMAL);
    assert(!eg_lifecycle_shutdown(&r));
    assert(r.mode == EG_BOOT_SAFE && calls == 6);
    assert(r.states[3] == EG_MANAGER_STOPPED && r.states[2] == EG_MANAGER_CLEANUP_FAILED);
    assert(r.states[1] == EG_MANAGER_RETAINED && r.states[0] == EG_MANAGER_RETAINED);
    assert(!eg_lifecycle_shutdown(&r) && calls == 6);
}

static void try_lifecycle(const eg_event_t *e, void *ctx)
{
    eg_lifecycle_t *r = ctx;
    (void)e;
    assert(!eg_lifecycle_shutdown(r));
    assert(eg_lifecycle_boot(r, false) == r->mode);
}

static void test_dispatch_guard(void)
{
    eg_lifecycle_t r;
    eg_event_bus_t b;
    eg_events_init(&b);
    assert(eg_lifecycle_init(&r, good, 4, &b));
    assert(eg_events_subscribe(&b, 9, try_lifecycle, &r));
    calls = 0;
    assert(eg_events_post(&b, (eg_event_t){9, 0, 0, 0}));
    assert(eg_events_dispatch(&b, 1) == 1 && calls == 0 && !r.attempted);
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_NORMAL && calls == 3);
    assert(eg_events_post(&b, (eg_event_t){9, 0, 0, 0}));
    assert(eg_events_dispatch(&b, 1) == 1 && calls == 3);
    assert(eg_lifecycle_shutdown(&r) && calls == 6);
}

static void test_invalid(void)
{
    eg_lifecycle_t r;
    eg_manager_t m[4];
    for (unsigned i=0; i<4; ++i) m[i]=good[i];
    calls = 0;
    m[2].dependencies = EG_MANAGER_BIT(1);
    assert(!eg_lifecycle_init(&r, m, 4, NULL));
    for (unsigned id = 0; id < EG_MANAGER_LIMIT; ++id) assert(r.states[id] == EG_MANAGER_ABSENT);
    assert(eg_lifecycle_boot(&r, false) == EG_BOOT_SAFE && calls == 0);
    m[2] = good[2];
    m[1].dependencies = EG_MANAGER_BIT(9);
    assert(!eg_lifecycle_init(&r, m, 4, NULL));
    m[1].dependencies = EG_MANAGER_BIT(2);
    assert(!eg_lifecycle_init(&r, m, 4, NULL));
    m[1] = good[1];
    m[0].dependencies = EG_MANAGER_BIT(3);
    assert(!eg_lifecycle_init(&r, m, 4, NULL));
    m[0] = good[0];
    m[3].id = 0;
    assert(!eg_lifecycle_init(&r, m, 4, NULL));
    assert(!eg_lifecycle_init(&r, m, EG_MANAGER_LIMIT+1, NULL));
}
static void test_high_owner_ids(void)
{
    eg_lifecycle_t r;
    eg_manager_t m[] = {
        {.name="root", .id=16, .flags=EG_MANAGER_REQUIRED},
        {.name="last", .id=23, .flags=EG_MANAGER_BOOT, .dependencies=EG_MANAGER_BIT(16), .stop=badstop},
        {.name="other", .id=0, .flags=EG_MANAGER_REQUIRED},
    };
    assert(eg_lifecycle_init(&r,m,3,NULL));
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_NORMAL);
    assert(!eg_lifecycle_shutdown(&r));
    assert(r.states[16]==EG_MANAGER_RETAINED && r.states[23]==EG_MANAGER_CLEANUP_FAILED);
    assert(r.states[0]==EG_MANAGER_STOPPED);
    m[1].dependencies=EG_MANAGER_BIT(24);
    assert(!eg_lifecycle_init(&r,m,3,NULL));
    m[1].id=24;
    assert(!eg_lifecycle_init(&r,m,3,NULL));
}
static void test_optional_dependencies(void)
{
    eg_lifecycle_t r;
    eg_manager_t m[]={
        {.name="root",.id=0,.flags=EG_MANAGER_REQUIRED},
        {.name="peer",.id=16,.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(0),.init=fail},
        {.name="tool",.id=17,.flags=EG_MANAGER_BOOT,.dependencies=EG_MANAGER_BIT(0),
         .optional_dependencies=EG_MANAGER_BIT(16),.stop=badstop},
    };
    calls=0;
    assert(eg_lifecycle_init(&r,m,3,NULL));
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_DEGRADED);
    assert(r.states[16]==EG_MANAGER_FAILED && r.states[17]==EG_MANAGER_ACTIVE);
    assert(!eg_lifecycle_shutdown(&r) && r.states[0]==EG_MANAGER_RETAINED);
    calls=0;m[1].init=NULL;
    assert(eg_lifecycle_init(&r,m,3,NULL));
    assert(eg_lifecycle_boot(&r,false)==EG_BOOT_NORMAL);
    assert(!eg_lifecycle_shutdown(&r) && r.states[16]==EG_MANAGER_RETAINED);
    m[1].optional_dependencies=EG_MANAGER_BIT(17);
    assert(!eg_lifecycle_init(&r,m,3,NULL));
    m[1].optional_dependencies=EG_MANAGER_BIT(0);
    assert(!eg_lifecycle_init(&r,m,3,NULL));
}
int main(void)
{
    test_optional_dependencies();
    test_high_owner_ids();
    test_events();
    test_lifecycle();
    test_failures();
    test_shutdown_failure();
    test_dispatch_guard();
    test_invalid();
    puts("Core runtime event and lifecycle tests passed");
    return 0;
}
