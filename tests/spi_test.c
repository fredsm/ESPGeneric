#include "eg_spi.h"
#include "eg_platform.h"
#include "sdkconfig.h"
#include <assert.h>
#include <limits.h>
#include <string.h>

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform = {
    .target = TARGET, .silicon_gpio_mask = (UINT64_C(1) << 55) - 1,
    .capabilities = EG_CAP_WIFI | EG_CAP_SPI | EG_CAP_I2C | EG_CAP_UART,
};
const eg_platform_info_t *eg_platform_info(void) { return &platform; }
bool eg_platform_gpio_exists(unsigned gpio) { return gpio < 55; }
static const void *external_ptr;
bool esp_ptr_internal(const void *p) { return p != external_ptr; }

typedef struct {
    bool open;
    int mosi, miso, sclk;
    unsigned clients;
} host_t;
struct spi_stub_device { bool open; spi_host_device_t host; int cs, hz; spi_transaction_t *pending; };
static host_t hosts[3];
static struct spi_stub_device devices[10];
static eg_resources_t resources;
static eg_spi_bus_t *logical[3];
static esp_err_t fail_init, fail_add, fail_remove, fail_free, fail_queue, fail_result;
static bool overspeed, wrong_result;
static unsigned calls, queued, reaped;
static TickType_t last_wait;
static uint8_t sent[64];
#define KEY(k,n) ((eg_resource_key_t){k,n})

static void owned(spi_host_device_t host)
{
    const uint8_t id = eg_resources_owner(&resources, KEY(EG_RESOURCE_SPI, host));
    assert(id != EG_RESOURCE_NO_OWNER);
    const host_t *h = &hosts[host];
    assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO, h->sclk)) == id);
    if (h->mosi >= 0) assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO,h->mosi)) == id);
    if (h->miso >= 0) assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO,h->miso)) == id);
}
esp_err_t spi_bus_initialize(spi_host_device_t h, const spi_bus_config_t *c, spi_dma_chan_t dma)
{
    ++calls;
    assert(h == SPI2_HOST || h == SPI3_HOST);
    assert(!hosts[h].open && dma == SPI_DMA_DISABLED);
    assert(c->max_transfer_sz == 64 && !c->flags && !c->intr_flags);
    assert(c->quadwp_io_num == -1 && c->quadhd_io_num == -1 &&
           c->data4_io_num == -1 && c->data5_io_num == -1 && c->data6_io_num == -1 &&
           c->data7_io_num == -1);
    if (h == SPI2_HOST) assert(c->sclk_io_num == 3 && c->mosi_io_num == 4 && c->miso_io_num == 6);
    else assert(c->sclk_io_num == 7 && c->mosi_io_num == (TEST_AUX_READ ? -1 : 8) &&
                c->miso_io_num == (TEST_AUX_READ ? 8 : -1));
    hosts[h] = (host_t){.mosi=c->mosi_io_num,.miso=c->miso_io_num,.sclk=c->sclk_io_num};
    owned(h);
    if (fail_init) return fail_init;
    hosts[h].open = true;
    return ESP_OK;
}
esp_err_t spi_bus_free(spi_host_device_t h)
{
    ++calls;
    assert(hosts[h].open && !hosts[h].clients);
    owned(h);
    if (fail_free) return fail_free;
    hosts[h].open = false;
    return ESP_OK;
}
esp_err_t spi_bus_add_device(spi_host_device_t h, const spi_device_interface_config_t *c,
                             spi_device_handle_t *out)
{
    ++calls;
    assert(hosts[h].open && !*out && c->queue_size == 1);
    owned(h);
    assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO,c->spics_io_num)) != EG_RESOURCE_NO_OWNER);
    if (h == SPI2_HOST && c->spics_io_num == 12)
        assert(c->mode == 3 && c->flags == SPI_DEVICE_POSITIVE_CS && c->clock_speed_hz == 2000000);
    else assert(!c->mode && !c->flags && c->clock_speed_hz == (h == SPI2_HOST ? 4000000 : 1000000));
    if (fail_add) return fail_add;
    for (unsigned n=0; n<10; ++n) if (!devices[n].open) {
        devices[n] = (struct spi_stub_device){.open=true,.host=h,.cs=c->spics_io_num,.hz=c->clock_speed_hz};
        *out = &devices[n];
        ++hosts[h].clients;
        return ESP_OK;
    }
    assert(false); return ESP_FAIL;
}
esp_err_t spi_device_get_actual_freq(spi_device_handle_t d, int *khz)
{
    ++calls;
    assert(d->open);
    *khz = d->hz / 1000 + (overspeed ? 1 : 0);
    return ESP_OK;
}
esp_err_t spi_bus_remove_device(spi_device_handle_t d)
{
    ++calls;
    assert(d->open && !d->pending && hosts[d->host].open);
    owned(d->host);
    assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO,d->cs)) != EG_RESOURCE_NO_OWNER);
    if (fail_remove) return fail_remove;
    d->open = false; --hosts[d->host].clients;
    return ESP_OK;
}
esp_err_t spi_device_queue_trans(spi_device_handle_t d, spi_transaction_t *t, TickType_t wait)
{
    ++calls;
    assert(d->open && !d->pending && !wait);
    owned(d->host);
    eg_spi_bus_t *b = logical[d->host];
    assert(b && t == &b->descriptor && b->driver.transaction);
    assert(t->length && t->length <= 512 && t->length % 8 == 0);
    if (t->tx_buffer) assert(t->tx_buffer == b->tx_words);
    if (t->rx_buffer) assert(t->rx_buffer == b->rx_words && t->rxlength == t->length);
    if (fail_queue) return fail_queue;
    d->pending = t; ++queued;
    return ESP_OK;
}
esp_err_t spi_device_get_trans_result(spi_device_handle_t d, spi_transaction_t **t, TickType_t wait)
{
    ++calls;
    assert(d->open && d->pending && wait && wait <= 100);
    owned(d->host);
    last_wait = wait;
    if (fail_result) return fail_result;
    spi_transaction_t *p = d->pending;
    if (p->tx_buffer) memcpy(sent, p->tx_buffer, p->length / 8);
    if (p->rx_buffer) memset(p->rx_buffer, 0x5a, p->rxlength / 8);
    *t = wrong_result ? NULL : p;
    d->pending = NULL;
    ++reaped;
    return ESP_OK;
}
static void setup(void)
{
    const eg_resource_policy_t p = {.gpio=eg_board_info()->assignable_gpio_mask,
        .controllers={[EG_RESOURCE_SPI-1]=eg_board_controller_mask(EG_BOARD_SPI)}};
    eg_resources_init(&resources, &p);
    memset(hosts,0,sizeof(hosts)); memset(devices,0,sizeof(devices));
    memset(logical,0,sizeof(logical)); memset(sent,0,sizeof(sent));
    calls=queued=reaped=0; last_wait=0; external_ptr=NULL;
    fail_init=fail_add=fail_remove=fail_free=fail_queue=fail_result=ESP_OK;
    overspeed=wrong_result=false;
}
#if TEST_BOUND
static void shared_io(void)
{
    setup();
    eg_spi_bus_t bus={0}, aux={0}, dup={0};
    eg_spi_device_t a={0}, b={0}, c={0}, d={0}, e={0}, extra={0};
    logical[1]=&bus; logical[2]=&aux;
    assert(eg_spi_bus_open(&bus,&resources,0,"missing")==ESP_ERR_NOT_FOUND);
    external_ptr=&bus;
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_ERR_INVALID_ARG);
    external_ptr=NULL;
    assert(!calls && !resources.count);
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_OK && resources.count==4);
    assert(eg_spi_bus_open(&dup,&resources,0,"display-bus")!=ESP_OK);
    assert(eg_spi_device_open(&a,&bus,1,"aux-1","spi")!=ESP_OK);
    assert(eg_spi_device_open(&a,&bus,1,"display-one","gpio")!=ESP_OK);
    assert(calls==1);
    assert(eg_spi_device_open(&a,&bus,1,"display-one","spi")==ESP_OK);
    assert(eg_spi_device_open(&b,&bus,1,"display-two","spi")==ESP_OK);
    assert(eg_spi_device_open(&extra,&bus,1,"display-one","spi")!=ESP_OK);
    assert(resources.count==6);
    assert(eg_spi_bus_close(&bus)!=ESP_OK);
    assert(eg_spi_bus_open(&aux,&resources,2,"aux-spi")==ESP_OK);
    assert(eg_spi_device_open(&c,&aux,3,"aux-1","spi")==ESP_OK);
    assert(eg_spi_device_open(&d,&aux,3,"aux-2","spi")==ESP_OK);
    assert(eg_spi_device_open(&e,&aux,3,"aux-3","spi")==ESP_OK);
    unsigned before=calls;
    assert(eg_spi_device_open(&extra,&aux,3,"aux-4","spi")==ESP_ERR_NOT_FOUND && calls==before);
    assert(resources.count==12 && !queued);
    uint8_t tx[64]={0x12}, rx[64]={0};
    assert(eg_spi_transfer(&a,tx,rx,64,1000)==ESP_OK && rx[63]==0x5a && sent[0]==0x12);
    assert(last_wait==100);
    assert(eg_spi_transfer(&a,NULL,rx,1,1)==ESP_OK && sent[0]==0 && last_wait==1);
    assert(eg_spi_transfer(&b,tx,NULL,1,20)==ESP_OK && sent[0]==0x12);
    if (TEST_AUX_READ) {
        assert(eg_spi_transfer(&c,tx,NULL,1,20)==ESP_ERR_INVALID_ARG);
        assert(eg_spi_transfer(&c,NULL,rx,1,20)==ESP_OK);
    } else {
        assert(eg_spi_transfer(&c,NULL,rx,1,20)==ESP_ERR_INVALID_ARG);
        assert(eg_spi_transfer(&c,tx,NULL,1,20)==ESP_OK);
    }
    assert(eg_spi_transfer(&a,tx,rx,65,20)==ESP_ERR_INVALID_ARG);
    assert(eg_spi_transfer(&a,tx,rx,SIZE_MAX,20)==ESP_ERR_INVALID_ARG);
    assert(eg_spi_transfer(&a,tx,rx,0,20)==ESP_ERR_INVALID_ARG);
    assert(eg_spi_transfer(&a,NULL,NULL,1,20)==ESP_ERR_INVALID_ARG);
    assert(eg_spi_transfer(&a,tx,rx,1,0)==ESP_ERR_INVALID_ARG);
    assert(eg_spi_transfer(&a,tx,rx,1,UINT_MAX)==ESP_ERR_INVALID_ARG);
    assert(queued==4 && reaped==4);
    assert(eg_spi_drain(&a,10)==ESP_ERR_INVALID_STATE);
    assert(eg_spi_device_close(&a)==ESP_OK && eg_spi_device_close(&b)==ESP_OK);
    assert(eg_spi_bus_close(&bus)==ESP_OK);
    assert(eg_spi_device_close(&c)==ESP_OK && eg_spi_device_close(&d)==ESP_OK &&
           eg_spi_device_close(&e)==ESP_OK && eg_spi_bus_close(&aux)==ESP_OK && !resources.count);
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_OK);
    assert(eg_spi_device_open(&a,&bus,1,"display-one","spi")==ESP_OK);
    assert(eg_spi_device_close(&a)==ESP_OK && eg_spi_bus_close(&bus)==ESP_OK);
}
static void timeout_drain(void)
{
    setup();
    eg_spi_bus_t bus={0};
    eg_spi_device_t a={0},b={0};
    logical[1]=&bus;
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_OK);
    assert(eg_spi_device_open(&a,&bus,1,"display-one","spi")==ESP_OK);
    assert(eg_spi_device_open(&b,&bus,2,"display-two","spi")==ESP_OK);
    uint8_t tx=0x33,rx=0;
    fail_queue=ESP_ERR_TIMEOUT;
    assert(eg_spi_transfer(&a,&tx,&rx,1,20)==ESP_ERR_TIMEOUT && !bus.pending && !bus.driver.transaction);
    fail_queue=ESP_OK;
    fail_result=ESP_ERR_TIMEOUT;
    assert(eg_spi_transfer(&a,&tx,&rx,1,20)==ESP_ERR_TIMEOUT && bus.pending && bus.driver.transaction);
    assert(rx==0 && queued==1 && !reaped);
    tx=0x77; rx=0xa5; /* SDK must not reference caller buffers once returned */
    unsigned before=calls;
    assert(eg_spi_transfer(&b,&tx,&rx,1,20)==ESP_ERR_INVALID_STATE);
    assert(eg_spi_drain(&b,20)==ESP_ERR_INVALID_STATE);
    assert(eg_spi_device_close(&a)!=ESP_OK && eg_spi_device_close(&b)!=ESP_OK);
    assert(eg_spi_bus_close(&bus)!=ESP_OK && calls==before);
    assert(eg_spi_drain(&a,20)==ESP_ERR_TIMEOUT && bus.pending);
    fail_result=ESP_OK;
    assert(eg_spi_drain(&a,20)==ESP_OK && !bus.pending && !bus.driver.transaction);
    assert(sent[0]==0x33 && rx==0xa5 && queued==1 && reaped==1);
    assert(eg_spi_transfer(&b,&tx,&rx,1,20)==ESP_OK && rx==0x5a);
    wrong_result=true;
    assert(eg_spi_transfer(&a,&tx,&rx,1,20)==ESP_ERR_INVALID_STATE);
    assert(bus.pending && bus.driver.quarantined && bus.driver.transaction);
    before=calls;
    assert(eg_spi_drain(&a,20)!=ESP_OK && eg_spi_transfer(&b,&tx,&rx,1,20)!=ESP_OK);
    assert(eg_spi_bus_close(&bus)!=ESP_OK && calls==before);
}
static void failures(void)
{
    setup();
    eg_spi_bus_t bus={0};
    eg_spi_device_t a={0};
    logical[1]=&bus;
    const eg_resource_key_t pin=KEY(EG_RESOURCE_GPIO,4);
    assert(eg_resources_claim(&resources,0,&pin,1));
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")!=ESP_OK && !calls && resources.count==1);
    assert(eg_resources_release(&resources,0,&pin,1));
    fail_init=ESP_ERR_NO_MEM;
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_ERR_NO_MEM && !resources.count);
    fail_init=ESP_OK;
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_OK);
    overspeed=true;
    assert(eg_spi_device_open(&a,&bus,1,"display-one","spi")==ESP_ERR_NOT_SUPPORTED);
    assert(!a.native && !a.registration_attempted && !bus.driver.clients && resources.count==4);
    overspeed=false;
    fail_add=ESP_ERR_NO_MEM;
    assert(eg_spi_device_open(&a,&bus,1,"display-one","spi")==ESP_ERR_NO_MEM);
    assert(a.driver.state==EG_DRIVER_CLEANUP_FAILED && bus.driver.quarantined && resources.count==5);
    unsigned before=calls;
    assert(eg_spi_device_close(&a)==ESP_ERR_INVALID_STATE && eg_spi_bus_close(&bus)!=ESP_OK && calls==before);
    setup();
    eg_spi_bus_t b={0};
    eg_spi_device_t c={0};
    assert(eg_spi_bus_open(&b,&resources,0,"display-bus")==ESP_OK);
    assert(eg_spi_device_open(&c,&b,1,"display-one","spi")==ESP_OK);
    fail_remove=ESP_FAIL;
    assert(eg_spi_device_close(&c)==ESP_FAIL && c.native && b.driver.quarantined && resources.count==5);
    before=calls;
    assert(eg_spi_device_close(&c)==ESP_FAIL && calls==before && eg_spi_bus_close(&b)!=ESP_OK);
    setup();
    eg_spi_bus_t fresh={0};
    assert(eg_spi_bus_open(&fresh,&resources,0,"display-bus")==ESP_OK);
    fail_free=ESP_FAIL;
    assert(eg_spi_bus_close(&fresh)==ESP_FAIL && fresh.installed && resources.count==4);
    before=calls; assert(eg_spi_bus_close(&fresh)==ESP_FAIL && calls==before);
}
static void stale_claim(void)
{
    setup();
    eg_spi_bus_t bus={0}; eg_spi_device_t dev={0};
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_OK);
    assert(eg_spi_device_open(&dev,&bus,1,"display-one","spi")==ESP_OK);
    const eg_resource_key_t cs=KEY(EG_RESOURCE_GPIO,11);
    assert(eg_resources_release(&resources,1,&cs,1));
    assert(eg_resources_claim(&resources,2,&cs,1));
    unsigned before=calls; uint8_t value=0;
    assert(eg_spi_transfer(&dev,&value,NULL,1,20)==ESP_ERR_INVALID_STATE);
    assert(eg_spi_device_close(&dev)==ESP_ERR_INVALID_STATE && calls==before);
    assert(eg_resources_owner(&resources,cs)==2);
}
#endif
int main(void)
{
    assert(eg_board_init()==ESP_OK);
#if TEST_BOUND
    shared_io(); timeout_drain(); failures(); stale_claim();
#else
    setup();
    eg_spi_bus_t bus={0}; eg_spi_device_t dev={0};
    uint8_t value=0;
    assert(eg_spi_bus_open(&bus,&resources,0,"display-bus")==ESP_ERR_INVALID_STATE);
    assert(eg_spi_device_open(&dev,&bus,1,"display-one","spi")==ESP_ERR_INVALID_STATE);
    assert(eg_spi_transfer(&dev,&value,NULL,1,20)==ESP_ERR_INVALID_STATE);
    assert(eg_spi_drain(&dev,20)==ESP_ERR_INVALID_STATE);
    assert(eg_spi_device_close(&dev)==ESP_OK && eg_spi_bus_close(&bus)==ESP_OK);
    assert(!calls && !resources.count);
#endif
    return 0;
}
