#include "eg_memory_arena.h"
#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
int64_t eg_test_clock_us(void){return 0;}
#endif
#include "eg_lifecycle.h"
#include "eg_board_generated.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_heap_caps.h"
#include <assert.h>
#include <string.h>

#define MIB (1024u*1024u)
static _Alignas(64) unsigned char data[6][32768];
static size_t charges[6], used, free_bytes, largest, dma_free, overhead;
static unsigned attempts, fail_at;
static uint32_t last_caps;
static eg_capacity_t capacity;
static bool initialized, fail_flash;
esp_err_t esp_flash_get_physical_size(void *chip, uint32_t *size)
{
    assert(!chip);
    *size=16*MIB;
    return fail_flash ? ESP_FAIL : ESP_OK;
}
bool esp_psram_is_initialized(void) { return initialized; }
size_t esp_psram_get_size(void)
{
    assert(initialized);
    return EG_BOARD_PSRAM_MB*MIB;
}

void heap_caps_get_info(multi_heap_info_t *info, uint32_t mask)
{
    assert((mask & MALLOC_CAP_8BIT) && !!(mask & MALLOC_CAP_INTERNAL) != !!(mask & MALLOC_CAP_SPIRAM));
    assert(used <= free_bytes);
    size_t bytes = (mask & MALLOC_CAP_SPIRAM) && !initialized ? 0 : free_bytes-used;
    if ((mask & MALLOC_CAP_DMA) && dma_free < bytes) bytes = dma_free;
    *info = (multi_heap_info_t){bytes, bytes, largest < bytes ? largest : bytes};
}
size_t heap_caps_get_total_size(uint32_t mask)
{
    return (mask & MALLOC_CAP_SPIRAM) && !initialized ? 0 : free_bytes;
}

static void probe_adapter(void)
{
    eg_capacity_input_t detected;
    free_bytes=largest=MIB;
    assert(eg_capacity_probe(&capacity,&detected));
    assert(capacity.faults==EG_CAPACITY_MISSING && !capacity.psram && detected.optional_psram);
    initialized=true;
    assert(eg_capacity_probe(&capacity,&detected));
    assert(detected.installed_mb==EG_BOARD_PSRAM_MB && detected.psram_bytes==EG_BOARD_PSRAM_MB*MIB);
    assert(capacity.internal==MIB && capacity.psram==MIB-65536);
    fail_flash=true;
    assert(!eg_capacity_probe(&capacity,&detected) && capacity.faults==EG_CAPACITY_FLASH);
    fail_flash=false;
}
void *heap_caps_aligned_alloc(size_t align, size_t bytes, uint32_t mask)
{
    last_caps = mask;
    if (++attempts == fail_at) return NULL;
    assert(bytes <= sizeof(data[0]) && bytes <= largest && align <= 64);
    assert(bytes+overhead <= free_bytes-used);
    for (unsigned i=0;i<6;i++) if (!charges[i]) {
        charges[i] = bytes+overhead;
        used += charges[i];
        assert(!((uintptr_t)data[i] % align));
        return data[i];
    }
    assert(0);
    return NULL;
}
void heap_caps_free(void *p)
{
    for (unsigned i=0;i<6;i++) if (data[i] == p) {
        assert(charges[i]);
        used -= charges[i];
        charges[i] = 0;
        return;
    }
    assert(0);
}

static void validate_capacity(void)
{
    eg_capacity_input_t in = {.flash_mb=16,.flash_bytes=16*MIB,.installed_mb=8,
        .internal_reserve=256,.exact_flash=true};
    eg_memory_info_t heap = {.internal={8192,4096,100,3000}};
    assert(eg_capacity_validate(&capacity,&in,&heap) && !capacity.psram && capacity.internal==3840);
    in.flash_bytes=0;
    assert(!eg_capacity_validate(&capacity,&in,&heap) && capacity.faults==EG_CAPACITY_FLASH);
    in.flash_bytes=32*MIB;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    in.exact_flash=false;
    assert(eg_capacity_validate(&capacity,&in,&heap));
    in.flash_bytes=8*MIB;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    in.flash_bytes=16*MIB;
    heap.internal.largest_free=4097;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    heap.internal.largest_free=3000;
    in.internal_reserve=4096;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    in.internal_reserve=256;
    in.enabled_mb=8;
    in.installed_mb=-1;
    in.exact_flash=true;
    assert(!eg_capacity_validate(&capacity,&in,&heap) && capacity.faults==EG_CAPACITY_PSRAM);
    in.installed_mb=8;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    in.optional_psram=true;
    assert(eg_capacity_validate(&capacity,&in,&heap) && capacity.faults==EG_CAPACITY_MISSING);
    assert(eg_memory_service_start(&capacity)==EG_GRANT_OK);
    assert(!eg_memory_service_pool(EG_POOL_PSRAM)->pool.capacity);
    assert(eg_memory_service_stop()==EG_GRANT_OK);
    in.psram_bytes=8*MIB;
    assert(!eg_capacity_validate(&capacity,&in,&heap)); /* missing provider */
    heap.psram=(eg_memory_pool_t){7*MIB,6*MIB,4*MIB,3*MIB};
    in.psram_reserve=65536;
    assert(eg_capacity_validate(&capacity,&in,&heap) && capacity.psram==6*MIB-65536);
    in.psram_bytes=32*MIB;
    assert(!eg_capacity_validate(&capacity,&in,&heap) && !capacity.psram);
    in.enabled_mb=32;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    in.installed_mb=32;
    assert(eg_capacity_validate(&capacity,&in,&heap));
    in.enabled_mb=0;
    assert(!eg_capacity_validate(&capacity,&in,&heap));
    in.enabled_mb=32;
    assert(eg_capacity_validate(&capacity,&in,&heap));
}

/* Synthetic pools only. Do not add these combinations to board definitions. */
static void capacity_matrix(void)
{
    const unsigned sizes[]={0,2,8,32};
    const unsigned kib[]={0,512,1024,2048};
    const eg_budget_rule_t category={"tools",512*1024,8*MIB,1,0,50,0,false};
    const eg_budget_rule_t member={"image",512*1024,2*MIB,1,1,25,0,false};
    for (unsigned flash=4;flash<=32;flash*=2) {
        for (unsigned i=0;i<4;i++) {
            unsigned mb=sizes[i], bytes=mb*MIB;
            eg_capacity_input_t in={.flash_mb=flash,.flash_bytes=flash*MIB,.exact_flash=true,
                .installed_mb=mb,.enabled_mb=mb,.psram_bytes=bytes,.internal_reserve=256};
            eg_memory_info_t heap={.internal={8192,4096,100,3000},
                                   .psram={bytes,bytes,bytes,bytes}};
            eg_capacity_t actual;
            assert(eg_capacity_validate(&actual,&in,&heap));
            assert(actual.internal==3840 && actual.psram==bytes);
            if (mb) {
                eg_resource_bounds_t parent, child;
                assert(eg_budget_bounds(&category,EG_RESOURCE_BYTES,actual.psram,0,1024,&parent)==EG_GRANT_OK);
                assert(eg_budget_bounds(&member,EG_RESOURCE_BYTES,parent.target,0,1024,&child)==EG_GRANT_OK);
                assert(child.target==kib[i]*1024);
                in.psram_reserve=65536;
                assert(eg_capacity_validate(&actual,&in,&heap) && actual.psram==bytes-65536);
                heap.psram.free=heap.psram.minimum_free=heap.psram.largest_free=65536;
                assert(!eg_capacity_validate(&actual,&in,&heap) && !actual.psram);
                in.psram_reserve=0;
            }
            in.flash_bytes/=2;
            assert(!eg_capacity_validate(&actual,&in,&heap) && (actual.faults&EG_CAPACITY_FLASH));
        }
    }
}

static void transactions(void)
{
    eg_budget_rule_t rules[]={{"work",0,8192,1,0,100,0,false},
        {"dma",1024,8192,1,1,50,0,false},{"cpu",1024,8192,1,2,50,0,false}};
    eg_budget_table_t t={rules,3,EG_RESOURCE_BYTES};
    eg_budget_row_t r[3]={{0},{.operation=3,.demand=8192},{.operation=4,.demand=4096}};
    eg_memory_block_t b[3]={{0},{.dma=true,.alignment=64},{0}};
    eg_memory_arena_t a={0};
    rules[1].mandatory=true;
    assert(eg_memory_bind(&a,EG_POOL_INTERNAL,100,512,16,&t,r,b,3)==EG_GRANT_UNAVAILABLE);
    rules[1].mandatory=false;
    assert(eg_memory_bind(&a,EG_POOL_INTERNAL,8192,512,16,&t,r,b,3)==EG_GRANT_OK);
    free_bytes=16384;
    largest=16384;
    dma_free=0;
    assert(eg_memory_apply(&a)==EG_GRANT_UNAVAILABLE && !used);
    dma_free=8192;
    fail_at=attempts+2;
    assert(eg_memory_apply(&a)==EG_GRANT_UNAVAILABLE && !used && !a.pool.committed);
    assert(!b[1].data && !b[2].data && !a.pool.sequence);
    fail_at=0;
    r[2].demand=0;
    largest=1023;
    assert(eg_memory_apply(&a)==EG_GRANT_UNAVAILABLE);
    largest=4099;
    b[1].alignment=3;
    assert(eg_memory_apply(&a)==EG_GRANT_INVALID);
    b[1].alignment=64;
    free_bytes=4608;
    overhead=8;
    assert(eg_memory_apply(&a)==EG_GRANT_UNAVAILABLE && !used); /* allocator overhead crosses reserve */
    overhead=0;
    assert(eg_memory_apply(&a)==EG_GRANT_OK && used==4096 && a.pool.observed==used);
    assert(last_caps==(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT));
    memset(b[1].data,42,4096);
    eg_grant_token_t old=r[1].grant.token;
    free_bytes=largest=16384;
    assert(eg_memory_apply(&a)==EG_GRANT_BUSY && r[1].proposed==8192);
    assert(eg_memory_quiesce(&a,1,old)==EG_GRANT_OK);
    assert(eg_memory_apply(&a)==EG_GRANT_OK && used==8192 && a.pool.committed==used);
    assert(((unsigned char *)b[1].data)[4095]==42);
    assert(eg_memory_release(&a,1,old,true)==EG_GRANT_STALE);
    old=r[1].grant.token;
    r[2].demand=4096;
    assert(eg_memory_apply(&a)==EG_GRANT_BUSY && !b[2].data);
    assert(eg_memory_quiesce(&a,1,old)==EG_GRANT_OK);
    /* Old and replacements need temporary headroom above the reserve. */
    assert(eg_memory_apply(&a)==EG_GRANT_UNAVAILABLE && used==8192);
    free_bytes=17408;
    assert(eg_memory_quiesce(&a,1,old)==EG_GRANT_OK);
    fail_at=attempts+2;
    assert(eg_memory_apply(&a)==EG_GRANT_UNAVAILABLE);
    assert(used==8192 && a.pool.committed==used && r[1].grant.token.sequence==old.sequence);
    assert(eg_memory_apply(&a)==EG_GRANT_BUSY); /* consent expired */
    assert(eg_memory_quiesce(&a,1,old)==EG_GRANT_OK);
    assert(eg_memory_apply(&a)==EG_GRANT_OK && used==8192 && a.pool.observed==used);
    assert(r[1].grant.amount==4096 && r[2].grant.amount==4096);
    assert(((unsigned char *)b[1].data)[4095]==42);
    assert(eg_memory_release(&a,2,r[2].grant.token,false)==EG_GRANT_RETAINED);
    assert(eg_memory_apply(&a)==EG_GRANT_RETAINED && eg_memory_stop(&a)==EG_GRANT_RETAINED);
    assert(eg_memory_release(&a,2,r[2].grant.token,true)==EG_GRANT_OK);
    assert(eg_memory_release(&a,1,r[1].grant.token,true)==EG_GRANT_OK);
    r[1].demand=2048;
    assert(!used && !a.pool.committed && !a.pool.observed && eg_memory_stop(&a)==EG_GRANT_OK);
    assert(!r[1].demand && !b[1].data);
}

static bool refuse, cancel;
static eg_grant_token_t token;
static int32_t start_pool(void) { return eg_memory_service_start(&capacity); }
static int32_t stop_pool(void) { return eg_memory_service_stop(); }
static int32_t start_owner(void)
{
    eg_memory_arena_t *a=eg_memory_service_pool(EG_POOL_PSRAM);
    a->rows[1].operation=10;
    a->rows[1].owner=1;
    a->rows[1].demand=8192;
    assert(eg_memory_apply(a)==EG_GRANT_OK && used==8192);
#ifdef EG_WORK_MONITOR
    uint32_t words[EG_PRESSURE_WORDS];
    assert(eg_work_page(1,words)&&words[3]==65536&&words[9]==8192&&words[10]>=8192&&words[11]==2);
#endif
    assert(last_caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    token=a->rows[1].grant.token;
    return cancel ? -1 : 0;
}
static int32_t stop_owner(void)
{
    return eg_memory_release(eg_memory_service_pool(EG_POOL_PSRAM),1,token,!refuse);
}
static void lifecycle(void)
{
    free_bytes=largest=MIB;
    eg_manager_t managers[]={
        {.name="pool",.id=0,.flags=EG_MANAGER_REQUIRED,.init=start_pool,.stop=stop_pool},
        {.name="owner",.id=1,.flags=EG_MANAGER_BOOT,.dependencies=1,.start=start_owner,.stop=stop_owner}
    };
    eg_lifecycle_t life;
    for (unsigned i=0;i<3;i++) {
        cancel=i==0;
        refuse=i==2;
        assert(eg_lifecycle_init(&life,managers,2,NULL));
        assert(eg_lifecycle_boot(&life,false)==(cancel ? EG_BOOT_DEGRADED : EG_BOOT_NORMAL));
        if (cancel) assert(!used);
        assert(eg_lifecycle_shutdown(&life)==!refuse);
        if (refuse) {
            assert(life.states[0]==EG_MANAGER_RETAINED && used==8192);
            assert(eg_memory_service_stop()==EG_GRANT_RETAINED);
            refuse=false;
            assert(!stop_owner() && !stop_pool());
        }
        assert(!used && !eg_memory_service_pool(EG_POOL_PSRAM));
    }
}

int main(void)
{
    capacity_matrix();
    probe_adapter();
    validate_capacity();
    transactions();
    lifecycle();
    return 0;
}
