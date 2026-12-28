#include <assert.h>
#include "eg_peripherals.h"
#include "eg_driver.h"

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={
    .target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_SPI|EG_CAP_UART|EG_CAP_SDMMC|EG_CAP_WIFI
};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned gpio){return gpio<55;}

typedef struct {
    eg_driver_t driver;
    eg_resources_t *resources;
    eg_peripherals_t *m;
    unsigned starts,stops,reads;
    esp_err_t start_error,stop_error,read_error;
    bool pending,bad;
    int32_t value;
} fake_t;
static esp_err_t hw_start(void *ctx)
{
    fake_t *f=ctx;
    ++f->starts;
    assert(!eg_peripherals_quiescent(f->m));
    assert(eg_peripherals_shutdown(f->m)==ESP_ERR_INVALID_STATE);
    return f->start_error;
}
static esp_err_t hw_stop(void *ctx)
{
    fake_t *f=ctx;
    ++f->stops;
    assert(!eg_peripherals_quiescent(f->m));
    return f->stop_error;
}
static const eg_driver_ops_t ops={.start=hw_start,.stop=hw_stop};
static esp_err_t open(void *ctx,const eg_board_device_t *d,uint8_t owner)
{
    fake_t *f=ctx;
    return eg_driver_start_device(&f->driver,f->resources,owner,d->id,d->driver,NULL,&ops,f);
}
static esp_err_t close(void *ctx){return eg_driver_stop(&((fake_t *)ctx)->driver);}
static esp_err_t sample(void *ctx,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *r)
{
    fake_t *f=ctx;
    ++f->reads;
    assert(f->driver.state==EG_DRIVER_ACTIVE && !eg_peripherals_quiescent(f->m));
    assert(kind==EG_MEASURE_LEVEL || kind==EG_MEASURE_TEMPERATURE_MC);
    if(f->pending){r->next_due_us=f->bad?now:now+1000;return f->read_error;}
    r->valid=true;r->value=f->value;r->sampled_us=UINT64_MAX;r->kind=EG_MEASURE_NONE;
    if(f->bad)r->next_due_us=now;
    return f->read_error;
}
static const eg_peripheral_provider_t p={
    .driver="gpio",.kind=EG_BOARD_GPIO,.open=open,.close=close,.sample=sample,
    .measurements=EG_MEASURE_BIT(EG_MEASURE_LEVEL)|EG_MEASURE_BIT(EG_MEASURE_TEMPERATURE_MC)
};

int main(void)
{
    eg_peripherals_t m={0};
    eg_capabilities_t caps;
    eg_event_bus_t events;eg_events_init(&events);
    assert(!eg_board_init());
    assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS));
    assert(eg_peripherals_availability(&m,"analog-one")==EG_PERIPHERAL_UNAVAILABLE);
    assert(!eg_peripherals_init(&m,NULL,0,&caps,&events));
    assert(caps.ready==EG_CAP_PERIPHERALS && eg_peripherals_quiescent(&m));
    assert(eg_peripherals_count(&m)==(TEST_BOUND?3u:0u));
    assert(!eg_peripherals_find(&m,"legacy"));
    assert(!eg_peripherals_at(&m,3));
    assert(eg_peripherals_availability(&m,"analog-one")==(
        TEST_BOUND?EG_PERIPHERAL_MISSING_PROVIDER:EG_PERIPHERAL_NOT_CONFIGURED));
    assert(!eg_peripherals_shutdown(&m) && !caps.ready);
    assert(!eg_peripherals_shutdown(&m));
    eg_peripheral_provider_t invalid[]={p,p};
    assert(eg_peripherals_init(&m,invalid,2,&caps,&events)==ESP_ERR_INVALID_ARG && !caps.ready);
    invalid[0].measurements=1;
    assert(eg_peripherals_init(&m,invalid,1,&caps,&events)==ESP_ERR_INVALID_ARG);
    invalid[0]=p;invalid[0].sample=NULL;
    assert(eg_peripherals_init(&m,invalid,1,&caps,&events)==ESP_ERR_INVALID_ARG);
    events.dispatching=true;
    assert(eg_peripherals_init(&m,&p,1,&caps,&events)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(!eg_peripherals_init(&m,&p,1,&caps,&events));
    eg_peripheral_session_t a={0},b={0};
    eg_resources_t resources;
    eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask};
    eg_resources_init(&resources,&policy);
    fake_t f={.resources=&resources,.m=&m},g={.resources=&resources,.m=&m};
    if(!TEST_BOUND){
        assert(eg_peripheral_open(&m,&a,"analog-one",16,&f)==ESP_ERR_NOT_FOUND && !f.starts);
        assert(!eg_peripherals_shutdown(&m));
        return 0;
    }
    assert(eg_peripherals_at(&m,0)==eg_board_find_device("analog-one"));
    assert(eg_peripherals_at(&m,1)==eg_board_find_device("analog-two"));
    assert(eg_peripherals_at(&m,2)==eg_board_find_device("sensor-one"));
    assert(eg_peripherals_availability(&m,"sensor-one")==EG_PERIPHERAL_MISSING_PROVIDER);
    assert(eg_peripheral_open(&m,&a,"sensor-one",16,&f)==ESP_ERR_NOT_SUPPORTED);
    caps.board&=~EG_CAP_GPIO;
    assert(eg_peripherals_availability(&m,"analog-one")==EG_PERIPHERAL_NOT_CONFIGURED);
    caps.board|=EG_CAP_GPIO;
    caps.silicon&=~EG_CAP_GPIO;
    assert(eg_peripherals_availability(&m,"analog-one")==EG_PERIPHERAL_UNSUPPORTED);
    caps.silicon|=EG_CAP_GPIO;
    eg_resource_key_t key={EG_RESOURCE_GPIO,3};
    assert(eg_resources_claim(&resources,8,&key,1));
    assert(eg_peripheral_open(&m,&a,"analog-one",16,&f)==ESP_ERR_INVALID_STATE && !f.starts);
    assert(eg_peripherals_quiescent(&m));
    assert(eg_resources_release(&resources,8,&key,1));
    f.start_error=ESP_FAIL;
    assert(eg_peripheral_open(&m,&a,"analog-one",16,&f)==ESP_FAIL && f.stops==1);
    assert(eg_peripherals_quiescent(&m) && !resources.count);
    f.start_error=ESP_OK;
    assert(!eg_peripheral_open(&m,&a,"analog-one",16,&f));
    assert(eg_resources_owner(&resources,key)==16);
    assert(eg_peripherals_availability(&m,"analog-one")==EG_PERIPHERAL_ACTIVE);
    assert(eg_peripheral_open(&m,&b,"analog-one",17,&g)==ESP_ERR_INVALID_STATE);
    assert(!eg_peripheral_open(&m,&b,"analog-two",17,&g));
    eg_peripheral_session_t copied=a;
    eg_peripheral_reading_t r;
    assert(eg_peripheral_read(&copied,EG_MEASURE_LEVEL,10,&r)==ESP_ERR_INVALID_STATE && !r.valid);
    assert(eg_peripheral_close(&copied)==ESP_ERR_INVALID_STATE);
    f.pending=true;
    assert(!eg_peripheral_read(&a,EG_MEASURE_LEVEL,10,&r) && !r.valid && r.next_due_us==1010);
    f.bad=true;
    assert(eg_peripheral_read(&a,EG_MEASURE_LEVEL,10,&r)==ESP_ERR_INVALID_RESPONSE && !r.valid && r.next_due_us==EG_PERIPHERAL_NO_DEADLINE);
    f.pending=false;f.bad=false;
    assert(!eg_peripheral_read(&a,EG_MEASURE_LEVEL,1010,&r) && r.valid && r.value==0 && r.sampled_us==1010 && r.kind==EG_MEASURE_LEVEL);
    f.value=-273150;
    assert(!eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,1011,&r) && r.value==-273150);
    assert(eg_peripheral_read(&a,EG_MEASURE_LEVEL,1012,&r)==ESP_ERR_INVALID_RESPONSE && !r.valid);
    assert(eg_peripheral_read(&a,EG_MEASURE_PRESSURE_PA,1013,&r)==ESP_ERR_NOT_SUPPORTED && !r.valid);
    f.read_error=ESP_FAIL;
    assert(eg_peripheral_read(&a,EG_MEASURE_LEVEL,1014,&r)==ESP_FAIL && !r.valid && !r.value);
    f.read_error=0;
    events.dispatching=true;
    assert(eg_peripheral_close(&a)==ESP_ERR_INVALID_STATE);
    assert(eg_peripheral_read(&a,EG_MEASURE_LEVEL,1015,&r)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(eg_capabilities_set_ready(&caps,EG_CAP_PERIPHERALS,false));
    assert(eg_peripheral_read(&a,EG_MEASURE_LEVEL,1016,&r)==ESP_ERR_INVALID_STATE);
    assert(!eg_peripheral_close(&a) && !a.self && eg_resources_owner(&resources,key)==EG_RESOURCE_NO_OWNER);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_PERIPHERALS,true));
    assert(!eg_peripheral_open(&m,&a,"analog-one",16,&f));
    f.stop_error=ESP_FAIL;
    unsigned stops=f.stops;
    assert(eg_peripheral_close(&a)==ESP_FAIL && f.stops==stops+1);
    assert(eg_peripherals_availability(&m,"analog-one")==EG_PERIPHERAL_QUARANTINED);
    assert(eg_peripheral_close(&a)==ESP_FAIL && f.stops==stops+1);
    assert(eg_resources_owner(&resources,key)==16);
    assert(!eg_peripheral_read(&b,EG_MEASURE_LEVEL,1016,&r) && r.valid);
    assert(!eg_peripheral_close(&b));
    assert(eg_peripheral_open(&m,&b,"analog-one",17,&g)==ESP_ERR_INVALID_STATE);
    assert(eg_peripherals_shutdown(&m)==ESP_ERR_INVALID_STATE && !eg_peripherals_quiescent(&m));
    g.start_error=ESP_FAIL;g.stop_error=ESP_ERR_INVALID_STATE;
    stops=g.stops;
    assert(eg_peripheral_open(&m,&b,"analog-two",17,&g)==ESP_FAIL);
    assert(b.cleanup_error==ESP_ERR_INVALID_STATE && g.stops==stops+1);
    assert(eg_peripherals_availability(&m,"analog-two")==EG_PERIPHERAL_QUARANTINED);
    assert(eg_peripheral_close(&b)==ESP_ERR_INVALID_STATE && g.stops==stops+1);
    assert(eg_resources_owner(&resources,(eg_resource_key_t){EG_RESOURCE_GPIO,4})==17);
    return 0;
}
