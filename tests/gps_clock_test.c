/* Exercise the actual adapter and system time service with a private clock. */
#include "eg_time.h"
#include "eg_gps.h"
#include <assert.h>
static uint64_t wall;
static unsigned writes;
static eg_time_t system_time;
eg_gps_t eg_gps;
uint64_t eg_system_uptime_us(void){return 0;}
esp_err_t eg_time_native_get(uint64_t *t){*t=wall;return ESP_OK;}
esp_err_t eg_time_native_set(uint64_t t){wall=t;writes++;return ESP_OK;}
static int config;
static bool eg_config_writable(int *p){return p==&config;}
static esp_err_t eg_manager_store(unsigned id,bool write,void *data,size_t size)
{
    (void)id;(void)write;(void)data;(void)size;
    return ESP_FAIL;
}
#define EG_BUILD_HAS_SYSTEM_TIME
#include "../main/gps_adapter.inc"
int main(void)
{
    assert(!eg_time_init(&system_time));
    gps_configure();
    assert(!eg_gps.clock_us(0));
    const uint64_t base=1709164800000000ULL;
    eg_time_sample_t sample={.epoch_us=base,.source=EG_TIME_RTC};
    assert(!eg_time_accept(&system_time,&sample,0));
    eg_gps.observe(base+100,0,500);
    assert(writes==2 && system_time.source==EG_TIME_GNSS && eg_gps.clock_us(500)==base+600);
    sample.source=EG_TIME_SNTP;sample.sampled_us=500;
    assert(!eg_time_accept(&system_time,&sample,500));
    wall+=3599999999ULL;
    eg_gps.observe(wall,3600000499ULL,3600000499ULL);
    assert(writes==3 && system_time.source==EG_TIME_SNTP);
    wall++;
    eg_gps.observe(wall,0,3600000500ULL);
    assert(writes==3);
    eg_gps.observe(wall,3600000500ULL,3600000500ULL);
    assert(writes==4 && system_time.source==EG_TIME_GNSS);
    sample.source=EG_TIME_MANUAL;sample.sampled_us=3600000500ULL;
    assert(!eg_time_accept(&system_time,&sample,sample.sampled_us));
    eg_gps.observe(base+3000,sample.sampled_us,sample.sampled_us);
    assert(writes==5 && system_time.source==EG_TIME_MANUAL && wall==base);
    eg_time_shutdown(&system_time);
    return 0;
}
