#include <assert.h>
#include "esp_heap_caps.h"
#include "esp_pm.h"
#include "eg_power.h"
#include "eg_pressure.h"
#include "eg_render_limits.h"

static uint32_t available=5000, largest=4000;
static int64_t now;
int64_t eg_test_clock_us(void){return now;}
uint64_t eg_system_uptime_us(void){return (uint64_t)now;}
size_t heap_caps_get_total_size(uint32_t caps){return caps&MALLOC_CAP_SPIRAM?0:10000;}
void heap_caps_get_info(multi_heap_info_t *h,uint32_t caps)
{
    if(caps&MALLOC_CAP_SPIRAM){*h=(multi_heap_info_t){0};return;}
    *h=(multi_heap_info_t){available,700,largest};
}

static void pressure(void)
{
    uint32_t w[16];
    assert(!eg_work_page(4,w)&&!eg_work_page(0,NULL));
    assert(eg_work_page(3,w)&&w[4]==256&&w[5]==8&&w[7]==3&&w[10]==512);
    assert(eg_work_page(1,w)&&!w[2]&&!w[7]&&!w[8]);
    assert(eg_work_page(0,w)&&w[2]==10000&&w[3]==500&&w[4]==9500&&w[8]==9300);
    assert(!eg_work_pressure());
    available=1500;largest=450;
    assert(!eg_work_pressure());
    --available;
    assert(eg_work_pressure());
    assert(eg_work_page(3,w)&&w[4]==128&&w[5]==4&&w[7]==1&&w[10]==256);
    assert(eg_work_page(0,w)&&w[12]==EG_PRESSURE_LOW&&w[13]==1);
    available=2500;largest=1000;
    assert(eg_work_pressure());
    now+=99999;
    assert(eg_work_pressure());
    --largest; /* Dead band cancels a pending recovery. */
    assert(eg_work_pressure());
    ++largest;
    now+=100000;
    assert(eg_work_pressure());
    now+=100000;
    assert(!eg_work_pressure());
    for(unsigned i=0;i<10000;++i){
        largest=749;
        assert(eg_work_pressure());
        largest=1000;
        assert(eg_work_pressure());
        now+=100000;
        assert(!eg_work_pressure());
    }
    assert(eg_work_page(0,w)&&w[13]==10001&&w[14]==10001&&!w[12]);
    --now;
    assert(eg_work_pressure());
    assert(eg_work_page(0,w)&&w[12]==EG_PRESSURE_CLOCK);
    largest=0;
    assert(eg_work_pressure());
    largest=2000;
    assert(eg_work_pressure());
    now+=100000;
    assert(!eg_work_pressure());
    eg_work_refused(EG_REFUSE_CACHE);
    assert(eg_work_pressure());
    now+=100000;
    assert(!eg_work_pressure());
}

int main(void)
{
    pressure();
    eg_power_t p={0};
    eg_capabilities_t caps;
    eg_event_bus_t bus;
    eg_events_init(&bus);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_POWER));
    assert(!eg_power_init(&p,&caps,&bus));
    assert(!eg_power_set_saving(&p,true)&&eg_work_saving());
    assert(eg_power_paint(&p,18,true)==ESP_ERR_INVALID_STATE);
    uint8_t packets=16;
    assert(eg_render_limits(&packets)==256&&packets==4);
    assert(!eg_power_request(&p,23,EG_POWER_REQUIRE_NO_SLEEP));
    assert(!eg_power_request(&p,16,EG_POWER_REQUIRE_PERFORMANCE));
    assert(!eg_work_saving()&&pm_held==3);
    packets=16;
    assert(eg_render_limits(&packets)==256&&packets==8);
    largest=1;
    packets=16;
    assert(eg_render_limits(&packets)==128&&packets==4&&pm_held==3);
    largest=2000;
    assert(eg_work_pressure());
    now+=100000;
    assert(!eg_work_pressure());
    assert(!eg_power_release(&p,16,EG_POWER_REQUIRE_PERFORMANCE)&&eg_work_saving());
    assert(!eg_power_set_saving(&p,false));
    assert(!eg_power_paint(&p,18,true));
    pm_fail_release=1;
    assert(eg_power_paint(&p,18,false)==ESP_FAIL);
    uint32_t w[16];
    assert(eg_work_page(2,w)&&w[3]==(1u<<18)&&w[4]==(1u<<23)&&w[9]==EG_REFUSE_POWER);
    assert(!eg_power_paint(&p,18,false)&&pm_held==2);
    assert(!eg_power_release(&p,23,EG_POWER_REQUIRE_NO_SLEEP));
    eg_power_status_t s;
    assert(!eg_power_set_saving(&p,true));
    now+=EG_POWER_IDLE_AFTER_US;
    assert(!eg_power_status(&p,&s)&&s.policy_allows_light_sleep&&s.idle_us==EG_POWER_IDLE_AFTER_US);
    assert(!eg_power_shutdown(&p)&&!eg_work_saving()&&!pm_held&&pm_acquires==pm_releases);
    return 0;
}
