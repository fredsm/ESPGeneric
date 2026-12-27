#include "eg_i2c.h"
#include "eg_platform.h"
#include "driver/i2c_master.h"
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

struct i2c_stub_bus { bool open; int port, sda, scl; unsigned devices; };
struct i2c_stub_device { struct i2c_stub_bus *bus; unsigned address; bool open; };
static struct i2c_stub_bus buses[2];
static struct i2c_stub_device devices[4];
static eg_resources_t resources;
static eg_i2c_bus_t *logical_buses[2];
static unsigned calls, transfers;
static esp_err_t fail_new, fail_add, fail_rm, fail_del, fail_transfer;
static const uint8_t *last_w;
static uint8_t *last_r;
static size_t last_wn, last_rn;
static int last_wait;
#define KEY(k, n) ((eg_resource_key_t){k, n})

static void assert_owned(const struct i2c_stub_bus *b)
{
    const uint8_t owner = eg_resources_owner(&resources, KEY(EG_RESOURCE_I2C, b->port));
    assert(owner != EG_RESOURCE_NO_OWNER);
    assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO, b->sda)) == owner);
    assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO, b->scl)) == owner);
}

esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *c, i2c_master_bus_handle_t *out)
{
    ++calls;
    assert(c->i2c_port == 0 || c->i2c_port == 1);
    assert(c->sda_io_num == c->i2c_port * 2 + 1 && c->scl_io_num == c->i2c_port * 2 + 2);
    assert(c->clk_source == I2C_CLK_SRC_DEFAULT && c->glitch_ignore_cnt == 7 &&
           !c->intr_priority && !c->trans_queue_depth &&
           !c->flags.enable_internal_pullup && !c->flags.allow_pd);
    struct i2c_stub_bus *b = &buses[c->i2c_port];
    assert(!b->open && !*out);
    *b = (struct i2c_stub_bus){.port=c->i2c_port, .sda=c->sda_io_num, .scl=c->scl_io_num};
    assert_owned(b);
    if (fail_new) return fail_new;
    b->open = true;
    *out = b;
    return ESP_OK;
}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b)
{
    ++calls;
    assert(b->open && !b->devices);
    assert_owned(b);
    if (fail_del) return fail_del;
    b->open = false;
    return ESP_OK;
}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b, const i2c_device_config_t *c,
                                   i2c_master_dev_handle_t *out)
{
    ++calls;
    assert(b->open && !*out);
    assert_owned(b);
    assert(c->dev_addr_length == I2C_ADDR_BIT_LEN_7 && c->device_address >= 8 &&
           c->device_address <= 0x77 && c->scl_speed_hz == (b->port ? 400000u : 100000u) &&
           !c->scl_wait_us && !c->flags.disable_ack_check);
    if (fail_add) return fail_add;
    for (unsigned n = 0; n < 4; ++n) {
        if (!devices[n].open) {
            devices[n] = (struct i2c_stub_device){b, c->device_address, true};
            *out = &devices[n];
            ++b->devices;
            return ESP_OK;
        }
    }
    assert(false);
    return ESP_FAIL;
}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d)
{
    ++calls;
    assert(d->open && d->bus->open && d->bus->devices);
    assert_owned(d->bus);
    if (fail_rm) return fail_rm;
    d->open = false;
    --d->bus->devices;
    return ESP_OK;
}

static esp_err_t transact(i2c_master_dev_handle_t d, const uint8_t *w, size_t wn,
                          uint8_t *r, size_t rn, int wait)
{
    ++calls;
    ++transfers;
    assert(d->open && d->bus->open);
    assert_owned(d->bus);
    assert(logical_buses[d->bus->port] && logical_buses[d->bus->port]->driver.transaction);
    assert(wn + rn <= EG_I2C_MAX_TRANSFER && wait > 0 && wait <= (int)EG_I2C_MAX_TIMEOUT_MS);
    last_w = w; last_r = r; last_wn = wn; last_rn = rn; last_wait = wait;
    if (r && rn) r[0] = (uint8_t)d->address; /* permit partial buffer even on error */
    return fail_transfer;
}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d, const uint8_t *w, size_t n, int wait)
{
    return transact(d, w, n, NULL, 0, wait);
}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d, uint8_t *r, size_t n, int wait)
{
    return transact(d, NULL, 0, r, n, wait);
}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d, const uint8_t *w, size_t wn,
                                     uint8_t *r, size_t rn, int wait)
{
    return transact(d, w, wn, r, rn, wait);
}
static void setup(void)
{
    const eg_resource_policy_t policy = {.gpio=eg_board_info()->assignable_gpio_mask,
        .controllers={[EG_RESOURCE_I2C-1]=eg_board_controller_mask(EG_BOARD_I2C)}};
    eg_resources_init(&resources, &policy);
    memset(buses, 0, sizeof(buses));
    memset(devices, 0, sizeof(devices));
    memset(logical_buses, 0, sizeof(logical_buses));
    calls = transfers = 0;
    fail_new = fail_add = fail_rm = fail_del = fail_transfer = ESP_OK;
}

#if TEST_BOUND
static void shared_and_io(void)
{
    setup();
    eg_i2c_bus_t bus = {0}, aux = {0}, duplicate_bus = {0};
    eg_i2c_device_t a = {0}, b = {0}, c = {0}, duplicate = {0};
    uint8_t tx[256] = {7}, rx[256] = {0};
    logical_buses[0] = &bus; logical_buses[1] = &aux;
    assert(eg_i2c_bus_open(&bus, &resources, 0, "missing") == ESP_ERR_NOT_FOUND);
    assert(!calls && !resources.count);
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") == ESP_OK);
    assert(resources.count == 3 && calls == 1);
    assert(eg_i2c_bus_open(&duplicate_bus, &resources, 0, "sensor-bus") != ESP_OK);
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") != ESP_OK);
    assert(eg_i2c_device_open(&a, &bus, 1, "aux-sensor", "i2c") != ESP_OK);
    assert(eg_i2c_device_open(&a, &bus, 1, "sensor-one", "gpio") != ESP_OK);
    assert(calls == 1);
    assert(eg_i2c_device_open(&a, &bus, 1, "sensor-one", "i2c") == ESP_OK);
    assert(eg_i2c_device_open(&b, &bus, 2, "sensor-two", "i2c") == ESP_OK);
    assert(eg_i2c_device_open(&duplicate, &bus, 1, "sensor-one", "i2c") != ESP_OK);
    assert(eg_i2c_bus_close(&bus) != ESP_OK);
    assert(eg_i2c_bus_open(&aux, &resources, 3, "aux-bus") == ESP_OK);
    assert(eg_i2c_device_open(&c, &aux, 4, "aux-sensor", "i2c") == ESP_OK);
    assert(resources.count == 6 && calls == 5 && !transfers);
    assert(eg_i2c_write(&a, tx, 256, 1000) == ESP_OK);
    assert(last_w == tx && last_wn == 256 && !last_r && !last_rn && last_wait == 1000);
    assert(eg_i2c_read(&b, rx, 1, 1) == ESP_OK && rx[0] == 67 && last_wait == 1);
    assert(eg_i2c_write_read(&c, tx, 1, rx, 255, 50) == ESP_OK && rx[0] == 66);
    assert(last_w == tx && last_r == rx && last_wn == 1 && last_rn == 255 && last_wait == 50);
    assert(eg_i2c_write_read(&a, tx, 0, rx, 1, 50) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_write_read(&a, tx, 256, rx, 1, 50) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_write(&a, tx, SIZE_MAX, 50) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_write(&a, NULL, 1, 50) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_read(&a, NULL, 1, 50) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_read(&a, rx, 0, 50) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_write(&a, tx, 1, 0) == ESP_ERR_INVALID_ARG);
    assert(eg_i2c_write(&a, tx, 1, UINT_MAX) == ESP_ERR_INVALID_ARG);
    assert(transfers == 3);
    assert(eg_driver_bus_begin(&a.driver));
    assert(eg_i2c_read(&b, rx, 1, 50) == ESP_ERR_INVALID_STATE);
    assert(eg_i2c_device_close(&a) != ESP_OK);
    assert(eg_i2c_read(&c, rx, 1, 50) == ESP_OK);
    assert(eg_driver_bus_end(&a.driver));
    fail_transfer = ESP_ERR_TIMEOUT;
    assert(eg_i2c_read(&a, rx, 1, 30) == ESP_ERR_TIMEOUT && !bus.driver.transaction);
    assert(a.driver.state == EG_DRIVER_ACTIVE);
    fail_transfer = ESP_FAIL;
    assert(eg_i2c_write(&a, tx, 1, 30) == ESP_FAIL && !bus.driver.transaction);
    fail_transfer = ESP_OK;
    assert(eg_i2c_read(&b, rx, 1, 50) == ESP_OK);
    assert(eg_i2c_device_close(&a) == ESP_OK && !a.native);
    assert(eg_i2c_read(&a, rx, 1, 1) == ESP_ERR_INVALID_STATE);
    assert(eg_i2c_device_close(&b) == ESP_OK && eg_i2c_bus_close(&bus) == ESP_OK);
    assert(resources.count == 3 && !bus.native);
    assert(eg_i2c_device_close(&c) == ESP_OK && eg_i2c_bus_close(&aux) == ESP_OK);
    assert(!resources.count);
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") == ESP_OK);
    assert(eg_i2c_device_open(&a, &bus, 1, "sensor-one", "i2c") == ESP_OK);
    assert(eg_i2c_device_close(&a) == ESP_OK && eg_i2c_bus_close(&bus) == ESP_OK);
}

static void failure_paths(void)
{
    setup();
    eg_i2c_bus_t bus = {0};
    eg_i2c_device_t a = {0}, b = {0}, c = {0};
    logical_buses[0] = &bus;
    const eg_resource_key_t pin = KEY(EG_RESOURCE_GPIO, 1);
    assert(eg_resources_claim(&resources, 0, &pin, 1));
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") != ESP_OK);
    assert(!calls && resources.count == 1);
    assert(eg_resources_release(&resources, 0, &pin, 1));
    fail_new = ESP_ERR_NO_MEM;
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") == ESP_ERR_NO_MEM);
    assert(!resources.count && bus.driver.state == EG_DRIVER_FAILED && !bus.native);
    fail_new = ESP_OK;
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") == ESP_OK);
    fail_add = ESP_ERR_NO_MEM;
    assert(eg_i2c_device_open(&a, &bus, 1, "sensor-one", "i2c") == ESP_ERR_NO_MEM);
    assert(!bus.driver.clients && a.driver.state == EG_DRIVER_FAILED && !a.native && resources.count == 3);
    fail_add = ESP_OK;
    assert(eg_i2c_device_open(&a, &bus, 1, "sensor-one", "i2c") == ESP_OK);
    assert(eg_i2c_device_open(&b, &bus, 2, "sensor-two", "i2c") == ESP_OK);
    fail_rm = ESP_FAIL;
    assert(eg_i2c_device_close(&a) == ESP_FAIL);
    assert(a.driver.state == EG_DRIVER_CLEANUP_FAILED && bus.driver.quarantined &&
           resources.count == 3 && a.native);
    const unsigned previous = calls;
    uint8_t data = 0;
    assert(eg_i2c_read(&b, &data, 1, 50) != ESP_OK);
    assert(eg_i2c_device_close(&a) == ESP_FAIL);
    assert(eg_i2c_device_open(&c, &bus, 3, "sensor-one", "i2c") != ESP_OK);
    assert(eg_i2c_bus_close(&bus) != ESP_OK && calls == previous);
    fail_rm = ESP_OK;
    assert(eg_i2c_device_close(&b) == ESP_OK);
    assert(eg_i2c_bus_close(&bus) != ESP_OK && resources.count == 3);
}

static void bus_cleanup_and_stale(void)
{
    setup();
    eg_i2c_bus_t bus = {0};
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") == ESP_OK);
    fail_del = ESP_FAIL;
    assert(eg_i2c_bus_close(&bus) == ESP_FAIL && bus.native && resources.count == 3);
    assert(bus.driver.state == EG_DRIVER_CLEANUP_FAILED && calls == 2);
    assert(eg_i2c_bus_close(&bus) == ESP_FAIL && calls == 2);
    setup();
    eg_i2c_bus_t other = {0};
    eg_i2c_device_t device = {0};
    logical_buses[0] = &other;
    assert(eg_i2c_bus_open(&other, &resources, 0, "sensor-bus") == ESP_OK);
    assert(eg_i2c_device_open(&device, &other, 1, "sensor-one", "i2c") == ESP_OK);
    const eg_resource_key_t pin = KEY(EG_RESOURCE_GPIO, 1);
    assert(eg_resources_release(&resources, 0, &pin, 1));
    assert(eg_resources_claim(&resources, 2, &pin, 1));
    uint8_t data = 0;
    assert(eg_i2c_read(&device, &data, 1, 50) == ESP_ERR_INVALID_STATE && calls == 2);
    assert(eg_i2c_device_close(&device) == ESP_ERR_INVALID_STATE && calls == 2);
    assert(eg_resources_owner(&resources, pin) == 2);
}
#endif
int main(void)
{
    assert(eg_board_init() == ESP_OK);
#if TEST_BOUND
    shared_and_io();
    failure_paths();
    bus_cleanup_and_stale();
#else
    setup();
    eg_i2c_bus_t bus = {0};
    eg_i2c_device_t device = {0};
    uint8_t data = 0;
    assert(eg_i2c_bus_open(&bus, &resources, 0, "sensor-bus") == ESP_ERR_INVALID_STATE);
    assert(eg_i2c_device_open(&device, &bus, 1, "sensor-one", "i2c") == ESP_ERR_INVALID_STATE);
    assert(eg_i2c_read(&device, &data, 1, 50) == ESP_ERR_INVALID_STATE);
    assert(eg_i2c_bus_close(&bus) == ESP_OK && eg_i2c_device_close(&device) == ESP_OK);
    assert(!calls && !resources.count);
#endif
    return 0;
}
