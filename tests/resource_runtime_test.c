#include <assert.h>
#include <stdio.h>
#include "eg_resources.h"
#include "eg_sdmmc_slots.h"
#include "eg_capabilities.h"
#include "eg_memory.h"
#include "esp_heap_caps.h"

#define GPIO(n) ((eg_resource_key_t){EG_RESOURCE_GPIO, (n)})
#define I2C(n) ((eg_resource_key_t){EG_RESOURCE_I2C, (n)})
#define BIT(n) (UINT64_C(1) << (n))

static void test_policy_and_ownership(void)
{
    eg_resources_t r;
    eg_resource_policy_t p = {0};
    assert(!eg_resources_gpio_policy(UINT64_MAX, UINT64_MAX, 0, false));
    p.gpio = eg_resources_gpio_policy(BIT(0)|BIT(1)|BIT(4)|BIT(63),
                                     BIT(0)|BIT(1)|BIT(2)|BIT(63), BIT(1), true);
    assert(p.gpio == (BIT(0)|BIT(63)));
    p.controllers[EG_RESOURCE_I2C - 1] = 2;
    eg_resources_init(&r, &p);
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(1)}, 1));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(2)}, 1));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(64)}, 1));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){I2C(0)}, 1));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){I2C(16)}, 1));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){{255, 0}}, 1));
    assert(!eg_resources_claim(&r, EG_RESOURCE_NO_OWNER, (eg_resource_key_t[]){GPIO(0)}, 1));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(0),GPIO(0)}, 2));
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(0),GPIO(2)}, 2));
    assert(r.count == 0);
    const eg_resource_key_t keys[] = {I2C(1), GPIO(63)};
    assert(eg_resources_claim(&r, 0, keys, 2));
    assert(eg_resources_claim(&r, 0, keys, 2) && r.count == 2);
    assert(!eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(0), GPIO(63)}, 2));
    assert(eg_resources_owner(&r, GPIO(0)) == EG_RESOURCE_NO_OWNER && r.count == 2);
    assert(eg_resources_claim(&r, 1, (eg_resource_key_t[]){GPIO(0)}, 1));
    assert(!eg_resources_release(&r, 0, (eg_resource_key_t[]){GPIO(63), GPIO(0)}, 2));
    assert(eg_resources_owner(&r, GPIO(63)) == 0 && r.count == 3);
    assert(eg_resources_release(&r, 0, keys, 2) && r.count == 1);
    assert(eg_resources_release_all(&r, 0) == 0);
    assert(eg_resources_release_all(&r, 1) == 1 && r.count == 0);
    assert(!eg_resources_release(&r, 1, keys, 2));
    assert(eg_resources_claim(&r, 16, keys, 2));
    assert(!eg_resources_claim(&r, 23, keys, 2));
    assert(eg_resources_owner(&r, GPIO(63)) == 16);
    assert(eg_resources_release_all(&r, 16) == 2);
    assert(eg_resources_claim(&r, 23, keys, 2));
    assert(!eg_resources_claim(&r, EG_RESOURCE_OWNER_LIMIT, keys, 2));
    assert(eg_resources_release_all(&r, 23) == 2);
    eg_resources_init(&r, NULL);
    assert(!eg_resources_claim(&r, 0, keys, 2));
}

static void test_capacity(void)
{
    eg_resources_t r;
    const eg_resource_policy_t p = {.gpio = UINT64_MAX};
    eg_resources_init(&r, &p);
    eg_resource_key_t keys[EG_RESOURCE_LIMIT];
    for (unsigned i = 0; i < EG_RESOURCE_LIMIT; ++i) keys[i] = GPIO(i);
    assert(eg_resources_claim(&r, 2, keys, EG_RESOURCE_LIMIT));
    assert(r.count == EG_RESOURCE_LIMIT);
    assert(!eg_resources_claim(&r, 2, (eg_resource_key_t[]){GPIO(0), GPIO(63)}, 2));
    assert(eg_resources_owner(&r, GPIO(63)) == EG_RESOURCE_NO_OWNER);
    assert(eg_resources_claim(&r, 2, keys, EG_RESOURCE_LIMIT));
    assert(eg_resources_release(&r, 2, keys, EG_RESOURCE_LIMIT));
    assert(r.count == 0);
    assert(eg_resources_claim(&r, 3, keys, EG_RESOURCE_LIMIT));
    assert(eg_resources_release_all(&r, 3) == EG_RESOURCE_LIMIT);
}

static void test_capabilities(void)
{
    eg_capabilities_t c;
    const uint32_t s3 = EG_CAP_WIFI | EG_CAP_BLE | EG_CAP_SPI | EG_CAP_PSRAM;
    const uint32_t board = EG_CAP_WIFI | EG_CAP_BLE | EG_CAP_PSRAM;
    const uint32_t compiled = EG_CAP_PSRAM | EG_CAP_DIAGNOSTICS | EG_CAP_DIAGNOSTIC_LOOPBACK;
    assert(eg_capabilities_init(&c, s3, board, compiled));
    assert(c.silicon == s3 && c.board == board && c.compiled == compiled && !c.ready);
    assert(!eg_capabilities_set_ready(&c, EG_CAP_WIFI, true));
    assert(!eg_capabilities_set_ready(&c, EG_CAP_PSRAM | EG_CAP_WIFI, true) && !c.ready);
    assert(!eg_capabilities_set_ready(&c, EG_CAP_DIAGNOSTIC_LOOPBACK, true));
    assert(eg_capabilities_set_ready(&c, EG_CAP_DIAGNOSTICS | EG_CAP_DIAGNOSTIC_LOOPBACK, true));
    assert(eg_capabilities_set_ready(&c, EG_CAP_PSRAM, true));
    assert(c.ready == compiled);
    assert(eg_capabilities_set_ready(&c, EG_CAP_DIAGNOSTICS, false));
    assert(c.ready == EG_CAP_PSRAM);
    assert(!eg_capabilities_set_ready(&c, UINT32_C(1) << 31, true));
    assert(!eg_capabilities_init(&c, EG_CAP_SPI, EG_CAP_WIFI, 0));
    assert(!c.silicon && !c.ready);
    assert(!eg_capabilities_init(&c, EG_CAP_SPI, 0, EG_CAP_WIFI));
    assert(!eg_capabilities_init(&c, EG_CAP_DIAGNOSTICS, 0, 0));
    assert(!eg_capabilities_init(&c, s3, board, EG_CAP_DIAGNOSTIC_LOOPBACK));
    const uint32_t p4 = EG_CAP_PSRAM | EG_CAP_MIPI_DSI | EG_CAP_ETHERNET_MAC;
    assert(eg_capabilities_init(&c, p4, 0, EG_CAP_PSRAM));
    assert(!eg_capabilities_set_ready(&c, EG_CAP_PSRAM, true));
    assert(!(c.silicon & EG_CAP_WIFI));
}

static bool psram;
static unsigned info_calls, total_calls;
void heap_caps_get_info(multi_heap_info_t *info, uint32_t caps)
{
    ++info_calls;
    if (caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT))
        *info = (multi_heap_info_t){700, 500, 400};
    else {
        assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        *info = psram ? (multi_heap_info_t){3500, 3000, 2500} : (multi_heap_info_t){0};
    }
}
size_t heap_caps_get_total_size(uint32_t caps)
{
    ++total_calls;
    if (caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)) return 1000;
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return psram ? 4096 : 0;
}
static void test_memory(void)
{
    eg_memory_info_t m;
    eg_memory_snapshot(&m);
    assert(m.internal.total == 1000 && m.internal.free == 700 &&
           m.internal.minimum_free == 500 && m.internal.largest_free == 400);
    assert(!m.psram.total && !m.psram.free && !m.psram.minimum_free && !m.psram.largest_free);
    psram = true;
    eg_memory_snapshot(&m);
    assert(m.psram.total == 4096 && m.psram.free == 3500 &&
           m.psram.minimum_free == 3000 && m.psram.largest_free == 2500);
    assert(info_calls == 4 && total_calls == 4);
}

static void test_sdmmc_slots(void)
{
    const eg_resource_policy_t policy={.controllers={[EG_RESOURCE_SDMMC-1]=3}};
    eg_resources_t r;
    for(unsigned first=0;first<2;++first){
        unsigned second=1-first;
        eg_resources_init(&r,&policy);
        eg_sdmmc_slots_t s={0};
        assert(!eg_sdmmc_begin(&s,&r,1,first,false,true,1)); /* foreign host */
        assert(eg_sdmmc_begin(&s,&r,1,first,false,false,0));
        assert(!eg_sdmmc_begin(&s,&r,2,second,false,false,0));
        assert(!eg_sdmmc_finish(&s,&r,2,first,true,false,true,1));
        assert(eg_sdmmc_finish(&s,&r,1,first,true,false,true,1));
        assert(eg_sdmmc_begin(&s,&r,2,second,false,true,1));
        assert(!eg_sdmmc_finish(&s,&r,2,second,false,true,true,1));
        assert(!s.uncertain && r.count==1);
        assert(eg_sdmmc_begin(&s,&r,2,second,false,true,1));
        assert(eg_sdmmc_finish(&s,&r,2,second,true,false,true,2));
        assert(r.count==2 && !eg_sdmmc_begin(&s,&r,2,first,true,true,2));
        assert(eg_sdmmc_begin(&s,&r,1,first,true,true,2));
        assert(eg_sdmmc_finish(&s,&r,1,first,true,false,true,1));
        assert(r.count==1 && eg_sdmmc_begin(&s,&r,2,second,true,true,1));
        assert(eg_sdmmc_finish(&s,&r,2,second,true,false,false,0));
        assert(!r.count && !s.active);
        assert(eg_sdmmc_begin(&s,&r,1,first,false,false,0));
        assert(eg_sdmmc_finish(&s,&r,1,first,true,false,true,1));
        assert(eg_sdmmc_begin(&s,&r,2,second,false,true,1));
        assert(!eg_sdmmc_finish(&s,&r,2,second,false,false,true,1));
        assert(s.uncertain && r.count==2 && !eg_sdmmc_begin(&s,&r,1,first,true,true,1));
    }
    eg_sdmmc_slots_t s={0};
    eg_resources_init(&r,&policy);
    assert(eg_sdmmc_begin(&s,&r,1,0,false,false,0));
    assert(eg_sdmmc_finish(&s,&r,1,0,true,false,true,1));
    assert(eg_sdmmc_begin(&s,&r,2,1,false,true,1));
    assert(eg_sdmmc_finish(&s,&r,2,1,true,false,true,2));
    assert(eg_sdmmc_begin(&s,&r,2,1,true,true,2));
    /* Unexpected whole-host shutdown must not release either lease. */
    assert(!eg_sdmmc_finish(&s,&r,2,1,true,false,false,0));
    assert(s.uncertain && r.count==2);
}

int main(void)
{
    test_sdmmc_slots();
    test_policy_and_ownership();
    test_capacity();
    test_capabilities();
    test_memory();
    puts("Resource, capability and memory runtime tests passed");
    return 0;
}
