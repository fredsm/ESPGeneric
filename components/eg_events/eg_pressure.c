#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
#include "eg_workload.h"
#include "esp_heap_caps.h"
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
#define ENTER() taskENTER_CRITICAL(&lock)
#define LEAVE() taskEXIT_CRITICAL(&lock)
#define clock_us esp_timer_get_time
#else
/* Deterministic single-threaded host adapter. */
extern int64_t eg_test_clock_us(void);
#define clock_us eg_test_clock_us
#define ENTER() ((void)0)
#define LEAVE() ((void)0)
#endif

typedef struct { uint32_t current, peak, owners; } usage_t;
static struct {
    int64_t last, healthy_since;
    uint32_t cause, entries, recoveries, performance, awake;
    uint32_t refused, reason, reclaimed, cache, peak_cache;
    usage_t tools, memory[2];
    bool saving, recovering;
} state;

static void increment(uint32_t *v)
{
    if (*v < UINT32_MAX) ++*v;
}

static void degrade(unsigned reason)
{
    if (!state.cause) increment(&state.entries);
    state.cause |= reason;
    state.recovering = false;
}

static uint32_t threshold(uint32_t total, unsigned percent)
{
    return (uint32_t)(((uint64_t)total * percent + 99) / 100);
}

static uint32_t maximum(uint32_t a, uint32_t b) { return a > b ? a : b; }

bool eg_work_pressure(void)
{
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    multi_heap_info_t h = {0};
    heap_caps_get_info(&h, caps);
    uint32_t total = heap_caps_get_total_size(caps), free = h.total_free_bytes;
    uint32_t reserve = EG_PRESSURE_INTERNAL_RESERVE;
    unsigned cause = 0;
    if (!total || free > total || !h.largest_free_block || h.largest_free_block > free)
        cause |= EG_PRESSURE_INVALID;
    if (free <= reserve || free < threshold(total, EG_PRESSURE_FREE_PERCENT))
        cause |= EG_PRESSURE_LOW;
    if (h.largest_free_block < threshold(free, EG_PRESSURE_LARGEST_PERCENT))
        cause |= EG_PRESSURE_FRAGMENTED;
    bool healthy = free >= threshold(total, EG_PRESSURE_RECOVER_FREE_PERCENT) &&
                   h.largest_free_block >= threshold(free, EG_PRESSURE_RECOVER_LARGEST_PERCENT);
    ENTER();
    const int64_t now = clock_us();
    if (now < 0 || now < state.last) cause |= EG_PRESSURE_CLOCK;
    state.last = now;
    if (cause) degrade(cause);
    else if (!healthy) state.recovering = false;
    else if (state.cause) {
        if (!state.recovering) {
            state.healthy_since = now;
            state.recovering = true;
        } else if (now - state.healthy_since >= EG_PRESSURE_RECOVERY_MS * INT64_C(1000)) {
            state.cause = 0;
            state.recovering = false;
            increment(&state.recoveries);
        }
    }
    bool limited = state.cause != 0;
    LEAVE();
    return limited;
}

void eg_work_power(bool saving, uint32_t performance, uint32_t awake)
{
    ENTER();
    state.saving = saving && !performance;
    state.performance = performance;
    state.awake = awake;
    LEAVE();
}

bool eg_work_saving(void)
{
    ENTER();
    bool saving = state.saving;
    LEAVE();
    return saving;
}

void eg_work_refused(unsigned reason)
{
    ENTER();
    state.reason = reason;
    increment(&state.refused);
    if (reason == EG_REFUSE_CACHE) degrade(EG_PRESSURE_ALLOC);
    LEAVE();
}

void eg_work_lane(unsigned owner, bool acquired)
{
    if (owner >= 32) return;
    uint32_t bit = UINT32_C(1) << owner;
    ENTER();
    usage_t *u = &state.tools;
    if (acquired) u->owners |= bit;
    else u->owners &= ~bit;
    u->current = (uint32_t)__builtin_popcount(u->owners);
    u->peak = maximum(u->peak, u->current);
    LEAVE();
}

void eg_work_memory(bool external, uint32_t current, uint32_t owners)
{
    ENTER();
    usage_t *u = &state.memory[external];
    u->current = current;
    u->peak = maximum(u->peak, current);
    u->owners = owners;
    LEAVE();
}

void eg_work_cache(int bytes, bool reclaimed)
{
    ENTER();
    if (bytes > 0) state.cache += (uint32_t)bytes;
    else {
        uint32_t released = (uint32_t)(-(int64_t)bytes);
        if (released > state.cache) released = state.cache;
        state.cache -= released;
        if (reclaimed) state.reclaimed = released > UINT32_MAX - state.reclaimed ?
                                        UINT32_MAX : state.reclaimed + released;
    }
    state.peak_cache = maximum(state.peak_cache, state.cache);
    LEAVE();
}

/* Read-only, versioned numeric snapshot. No heap or SDK calls under the lock. */
bool eg_work_page(unsigned page, uint32_t w[EG_PRESSURE_WORDS])
{
    if (!w || page >= EG_PRESSURE_PAGES) return false;
    memset(w, 0, sizeof(*w) * EG_PRESSURE_WORDS);
    w[0] = 1;
    w[1] = page;
    if (page < 2) {
        uint32_t caps = MALLOC_CAP_8BIT | (page ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL);
        multi_heap_info_t h = {0};
        heap_caps_get_info(&h, caps);
        w[2] = heap_caps_get_total_size(caps);
        w[3] = page ? EG_PRESSURE_PSRAM_RESERVE : EG_PRESSURE_INTERNAL_RESERVE;
        w[4] = w[2] > w[3] ? w[2] - w[3] : 0;
        w[5] = h.total_free_bytes;
        w[6] = h.largest_free_block;
        w[7] = w[2] >= w[5] ? w[2] - w[5] : 0;
        w[8] = w[2] >= h.minimum_free_bytes ? w[2] - h.minimum_free_bytes : 0;
        ENTER();
        usage_t u = state.memory[page];
        w[9] = u.current; w[10] = u.peak; w[11] = u.owners;
        if (!page) {
            w[12] = state.cause; w[13] = state.entries;
            w[14] = state.recoveries; w[15] = state.recovering;
        }
        LEAVE();
    } else if (page == 2) {
        ENTER();
        w[2] = state.saving; w[3] = state.performance; w[4] = state.awake;
        w[5] = state.tools.current; w[6] = state.tools.peak; w[7] = state.tools.owners;
        w[8] = state.refused; w[9] = state.reason;
        w[10] = state.cache; w[11] = state.peak_cache; w[12] = state.reclaimed;
#ifdef EG_LIMIT_TOOLS_MAX
        w[13] = state.cause ? EG_LIMIT_TOOLS_MIN :
            maximum(EG_LIMIT_TOOLS_MIN, (2u * EG_LIMIT_TOOLS_PCT / 100u));
        if (w[13] > EG_LIMIT_TOOLS_MAX) w[13] = EG_LIMIT_TOOLS_MAX;
#endif
        w[14] = EG_PRESSURE_RECOVERY_MS;
        w[15] = state.cause;
        LEAVE();
    } else {
        ENTER();
        w[2] = state.cause != 0;
        w[3] = state.saving;
        LEAVE();
        /* Provider targets, not live allocations. Zero for unconfigured rules. */
#ifdef EG_LIMIT_RENDER_MAX
        w[4] = EG_WORK_ALLOWANCE(RENDER,512,EG_RESOURCE_BYTES,w[2]);
#endif
#ifdef EG_LIMIT_REFRESH_MAX
        w[5] = EG_WORK_ALLOWANCE(REFRESH,16,EG_RESOURCE_COUNT,w[2]||w[3]);
#endif
#ifdef EG_LIMIT_INPUT_MAX
        w[6] = EG_WORK_ALLOWANCE(INPUT,8,EG_RESOURCE_COUNT,w[2]);
#endif
#ifdef EG_LIMIT_INTERFACES_MAX
        w[7] = EG_WORK_ALLOWANCE(INTERFACES,3,EG_RESOURCE_COUNT,w[2]);
#endif
#ifdef EG_LIMIT_SESSIONS_MAX
        w[8] = EG_WORK_ALLOWANCE(SESSIONS,1,EG_RESOURCE_COUNT,w[2]);
#endif
#ifdef EG_LIMIT_HTTPS_MAX
        w[9] = EG_WORK_ALLOWANCE(HTTPS,68,EG_RESOURCE_BYTES,w[2]);
        if (w[9] > 68) w[9] = 68;
#endif
#ifdef EG_LIMIT_OTA_MAX
        w[10] = EG_WORK_ALLOWANCE(OTA,1024,EG_RESOURCE_BYTES,w[2]) & ~15u;
#endif
#ifdef EG_LIMIT_AUTOMATION_MAX
        w[11] = EG_WORK_ALLOWANCE(AUTOMATION,8,EG_RESOURCE_COUNT,w[2]);
#endif
#ifdef EG_LIMIT_FILES_MAX
        w[12] = EG_WORK_ALLOWANCE(FILES,4,EG_RESOURCE_COUNT,w[2]);
#endif
#ifdef EG_LIMIT_CACHE_MAX
        if (!w[2]) w[13] = EG_WORK_TARGET(CACHE,4096,EG_RESOURCE_BYTES);
#endif
#ifdef EG_LIMIT_TRANSFER_MAX
        w[14] = EG_WORK_ALLOWANCE(TRANSFER,4096,EG_RESOURCE_BYTES,w[2]);
#endif
#ifdef EG_LIMIT_EVENTS_MAX
        w[15] = EG_WORK_TARGET(EVENTS,8,EG_RESOURCE_COUNT);
#endif
    }
    return true;
}
#endif
