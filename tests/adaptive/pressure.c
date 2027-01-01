#include <stdbool.h>
#include "esp_heap_caps.h"

#include "eg_pressure.h"
bool test_pressure;
static int64_t now;
int64_t eg_test_clock_us(void){return now;}
void test_recover(void)
{
    test_pressure=false;
    (void)eg_work_pressure();
    now+=EG_PRESSURE_RECOVERY_MS*INT64_C(1000);
    (void)eg_work_pressure();
}
void heap_caps_get_info(multi_heap_info_t *info,uint32_t caps)
{
    (void)caps;
    info->total_free_bytes=4096;
    info->largest_free_block=test_pressure?128:4096;
}
size_t heap_caps_get_total_size(uint32_t caps)
{
    (void)caps;
    return 8192;
}
