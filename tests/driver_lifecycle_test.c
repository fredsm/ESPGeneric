#include "eg_driver.h"
#include "eg_lifecycle.h"
#include "eg_platform.h"
#include "sdkconfig.h"
#include <assert.h>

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

typedef struct {
    eg_driver_t *driver;
    eg_resources_t *resources;
    eg_resource_key_t expected;
    unsigned starts, stops;
    esp_err_t start_result, stop_result;
    bool transaction, leave_open;
} fake_t;

static esp_err_t fake_start(void *arg)
{
    fake_t *f = arg;
    ++f->starts;
    assert(f->driver->state == EG_DRIVER_STARTING);
    assert(eg_driver_stop(f->driver) == ESP_ERR_INVALID_STATE);
    if (f->expected.kind != EG_RESOURCE_KIND_COUNT)
        assert(eg_resources_owner(f->resources, f->expected) == f->driver->owner);
    if (f->transaction) {
        assert(eg_driver_bus_begin(f->driver));
        assert(!eg_driver_bus_begin(f->driver));
        if (!f->leave_open) assert(eg_driver_bus_end(f->driver));
    }
    return f->start_result;
}
static esp_err_t fake_stop(void *arg)
{
    fake_t *f = arg;
    ++f->stops;
    assert(f->driver->state == EG_DRIVER_STOPPING);
    if (f->expected.kind != EG_RESOURCE_KIND_COUNT)
        assert(eg_resources_owner(f->resources, f->expected) == f->driver->owner);
    if (f->transaction && !f->leave_open) {
        assert(eg_driver_bus_begin(f->driver));
        assert(eg_driver_bus_end(f->driver));
    }
    return f->stop_result;
}
static const eg_driver_ops_t ops = {.start=fake_start, .stop=fake_stop};
#define KEY(kind_, index_) ((eg_resource_key_t){kind_, index_})
#define NO_KEY KEY(EG_RESOURCE_KIND_COUNT, 0)
#define DEV "fixture-driver"

static void setup(eg_resources_t *r)
{
    eg_resource_policy_t policy = {
        .gpio = eg_board_info()->assignable_gpio_mask,
        .controllers = {
            [EG_RESOURCE_SPI-1] = eg_board_controller_mask(EG_BOARD_SPI),
            [EG_RESOURCE_I2C-1] = eg_board_controller_mask(EG_BOARD_I2C),
            [EG_RESOURCE_UART-1] = eg_board_controller_mask(EG_BOARD_UART),
        },
    };
    eg_resources_init(r, &policy);
}

#if TEST_VERIFIED
static void exclusive(void)
{
    eg_resources_t r;
    setup(&r);
    eg_driver_t led = {0}, other = {0}, uart = {0};
    fake_t l = {.driver=&led, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 9)};
    fake_t u = {.driver=&uart, .resources=&r, .expected=KEY(EG_RESOURCE_UART, 1)};
    assert(eg_driver_start_device(&led, &r, 0, "status-led", "wrong", NULL, &ops, &l) == ESP_ERR_INVALID_ARG);
    assert(eg_driver_start_device(&led, &r, 0, "missing", DEV, NULL, &ops, &l) == ESP_ERR_NOT_FOUND);
    assert(eg_driver_start_device(&led, &r, EG_RESOURCE_OWNER_LIMIT, "status-led", DEV, NULL, &ops, &l) != ESP_OK);
    assert(l.starts == 0 && r.count == 0);
    assert(eg_driver_start_device(&led, &r, 0, "status-led", DEV, NULL, &ops, &l) == ESP_OK);
    assert(r.count == 1 && l.starts == 1);
    /* Even the same manager ID cannot double-claim through another handle. */
    assert(eg_driver_start_device(&other, &r, 0, "status-led", DEV, NULL, &ops, &l) != ESP_OK);
    assert(eg_driver_start_device(&other, &r, 1, "status-led", DEV, NULL, &ops, &l) != ESP_OK);
    assert(eg_driver_start_device(&led, &r, 0, "status-led", DEV, NULL, &ops, &l) != ESP_OK);
    assert(l.starts == 1 && r.count == 1);
    assert(eg_driver_start_device(&uart, &r, 1, "gps-one", DEV, NULL, &ops, &u) == ESP_OK);
    assert(r.count == 4 && eg_resources_owner(&r, KEY(EG_RESOURCE_GPIO, 8)) == 1);
    assert(eg_driver_stop(&led) == ESP_OK && r.count == 3 && l.stops == 1);
    assert(eg_driver_stop(&led) == ESP_OK && l.stops == 1);
    assert(eg_driver_stop(&uart) == ESP_OK && r.count == 0);
    assert(eg_driver_start_device(&led, &r, 0, "status-led", DEV, NULL, &ops, &l) == ESP_OK);
    assert(eg_driver_stop(&led) == ESP_OK && r.count == 0);
}

static void rollback(void)
{
    eg_resources_t r;
    setup(&r);
    eg_driver_t bus = {0};
    fake_t b = {.driver=&bus, .resources=&r, .expected=KEY(EG_RESOURCE_SPI, 1),
                .start_result=ESP_FAIL};
    eg_resource_key_t occupied = KEY(EG_RESOURCE_GPIO, 4);
    assert(eg_resources_claim(&r, 2, &occupied, 1));
    assert(eg_driver_start_bus(&bus, &r, 2, "display-bus", &ops, &b) != ESP_OK);
    assert(r.count == 1 && b.starts == 0);
    assert(eg_resources_owner(&r, KEY(EG_RESOURCE_SPI, 1)) == EG_RESOURCE_NO_OWNER);
    assert(eg_resources_release(&r, 2, &occupied, 1));
    assert(eg_driver_start_bus(&bus, &r, 2, "display-bus", &ops, &b) == ESP_FAIL);
    assert(bus.state == EG_DRIVER_FAILED && bus.error == ESP_FAIL && bus.cleanup_error == ESP_OK);
    assert(b.starts == 1 && b.stops == 1 && r.count == 0);
    b.stop_result = ESP_ERR_INVALID_ARG;
    assert(eg_driver_start_bus(&bus, &r, 2, "display-bus", &ops, &b) == ESP_FAIL);
    assert(bus.state == EG_DRIVER_CLEANUP_FAILED && bus.cleanup_error == ESP_ERR_INVALID_ARG);
    assert(r.count == 4);
    assert(eg_driver_stop(&bus) == ESP_ERR_INVALID_ARG && b.stops == 2);
    assert(eg_driver_start_bus(&bus, &r, 2, "display-bus", &ops, &b) != ESP_OK);
}

static void shared(void)
{
    eg_resources_t r, foreign;
    setup(&r);
    setup(&foreign);
    eg_driver_t spi = {0}, i2c = {0}, a = {0}, b = {0}, c = {0}, d = {0}, duplicate = {0};
    fake_t s = {.driver=&spi, .resources=&r, .expected=KEY(EG_RESOURCE_SPI, 1)};
    fake_t i = {.driver=&i2c, .resources=&r, .expected=KEY(EG_RESOURCE_I2C, 0)};
    fake_t x = {.driver=&a, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 11), .transaction=true};
    fake_t y = {.driver=&b, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 12), .transaction=true};
    fake_t z = {.driver=&c, .resources=&r, .expected=NO_KEY, .transaction=true};
    fake_t w = {.driver=&d, .resources=&r, .expected=NO_KEY, .transaction=true};
    assert(eg_driver_start_bus(&spi, &r, 0, "gps-uart", &ops, &s) == ESP_ERR_INVALID_ARG);
    assert(eg_driver_start_bus(&spi, &r, 0, "display-bus", &ops, &s) == ESP_OK);
    assert(eg_driver_start_bus(&i2c, &r, 1, "sensor-bus", &ops, &i) == ESP_OK);
    assert(r.count == 7);
    assert(eg_driver_start_device(&a, &r, 2, "display-one", DEV, NULL, &ops, &x) != ESP_OK);
    assert(eg_driver_start_device(&a, &r, 2, "display-one", DEV, &i2c, &ops, &x) != ESP_OK);
    assert(eg_driver_start_device(&a, &foreign, 2, "display-one", DEV, &spi, &ops, &x) != ESP_OK);
    assert(x.starts == 0);
    assert(eg_driver_start_device(&a, &r, 2, "display-one", DEV, &spi, &ops, &x) == ESP_OK);
    assert(eg_driver_start_device(&b, &r, 2, "display-two", DEV, &spi, &ops, &y) == ESP_OK);
    assert(eg_driver_start_device(&c, &r, 3, "sensor-one", DEV, &i2c, &ops, &z) == ESP_OK);
    assert(eg_driver_start_device(&d, &r, 4, "sensor-two", DEV, &i2c, &ops, &w) == ESP_OK);
    assert(r.count == 9);
    assert(eg_driver_start_device(&duplicate, &r, 3, "sensor-one", DEV, &i2c, &ops, &z) != ESP_OK);
    assert(eg_driver_stop(&spi) == ESP_ERR_INVALID_STATE && s.stops == 0);
    assert(eg_driver_stop(&i2c) == ESP_ERR_INVALID_STATE && i.stops == 0);
    assert(!eg_driver_bus_begin(&spi));
    assert(eg_driver_bus_begin(&a));
    assert(!eg_driver_bus_begin(&b) && !eg_driver_bus_end(&b));
    assert(eg_driver_stop(&a) == ESP_ERR_INVALID_STATE && eg_driver_stop(&b) == ESP_ERR_INVALID_STATE);
    assert(eg_driver_bus_begin(&c) && eg_driver_bus_end(&c)); /* independent bus */
    assert(eg_driver_bus_end(&a) && !eg_driver_bus_end(&a));
    assert(eg_driver_stop(&a) == ESP_OK && r.count == 8);
    assert(eg_driver_stop(&b) == ESP_OK && r.count == 7);
    assert(eg_driver_stop(&spi) == ESP_OK && r.count == 3);
    assert(eg_driver_stop(&c) == ESP_OK && eg_driver_stop(&d) == ESP_OK);
    assert(eg_driver_stop(&i2c) == ESP_OK && r.count == 0);
}

static void shared_failure(void)
{
    eg_resources_t r;
    setup(&r);
    eg_driver_t bus = {0}, child = {0}, other = {0};
    fake_t b = {.driver=&bus, .resources=&r, .expected=KEY(EG_RESOURCE_I2C, 0)};
    fake_t c = {.driver=&child, .resources=&r, .expected=NO_KEY, .transaction=true, .start_result=ESP_FAIL};
    fake_t o = {.driver=&other, .resources=&r, .expected=NO_KEY, .transaction=true};
    assert(eg_driver_start_bus(&bus, &r, 0, "sensor-bus", &ops, &b) == ESP_OK);
    assert(eg_driver_start_device(&child, &r, 1, "sensor-one", DEV, &bus, &ops, &c) == ESP_FAIL);
    assert(child.state == EG_DRIVER_FAILED && !bus.clients && r.count == 3);
    c.stop_result = ESP_FAIL;
    assert(eg_driver_start_device(&child, &r, 1, "sensor-one", DEV, &bus, &ops, &c) == ESP_FAIL);
    assert(child.state == EG_DRIVER_CLEANUP_FAILED && bus.clients && r.count == 3);
    assert(eg_driver_stop(&bus) != ESP_OK);
    assert(!eg_driver_bus_begin(&child));
    assert(eg_driver_start_device(&other, &r, 2, "sensor-one", DEV, &bus, &ops, &o) != ESP_OK);
    /* Uncertain device cleanup quarantines even otherwise free bus slots. */
    assert(bus.quarantined);
    assert(eg_driver_stop(&child) == ESP_FAIL && c.stops == 2);
    assert(eg_driver_start_device(&other, &r, 2, "sensor-two", DEV, &bus, &ops, &o) != ESP_OK);
    assert(eg_driver_stop(&bus) != ESP_OK);
}

static void shutdown_failure(void)
{
    eg_resources_t r;
    setup(&r);
    eg_driver_t bus = {0}, child = {0}, other = {0};
    fake_t b = {.driver=&bus, .resources=&r, .expected=KEY(EG_RESOURCE_SPI, 1)};
    fake_t c = {.driver=&child, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 11),
                .transaction=true, .stop_result=ESP_FAIL};
    fake_t o = {.driver=&other, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 12)};
    assert(eg_driver_start_bus(&bus, &r, 0, "display-bus", &ops, &b) == ESP_OK);
    assert(eg_driver_start_device(&child, &r, 1, "display-one", DEV, &bus, &ops, &c) == ESP_OK);
    assert(eg_driver_start_device(&other, &r, 2, "display-two", DEV, &bus, &ops, &o) == ESP_OK);
    assert(eg_driver_stop(&child) == ESP_FAIL);
    assert(child.state == EG_DRIVER_CLEANUP_FAILED && bus.quarantined && r.count == 6);
    assert(eg_resources_owner(&r, KEY(EG_RESOURCE_GPIO, 11)) == 1);
    assert(!eg_driver_bus_begin(&other) && eg_driver_stop(&bus) != ESP_OK);
    assert(eg_driver_stop(&child) == ESP_FAIL && c.stops == 1);
    assert(eg_driver_stop(&other) == ESP_OK && r.count == 5);
    assert(eg_driver_stop(&bus) != ESP_OK && b.stops == 0);
}

static void abandoned_transaction(void)
{
    eg_resources_t r;
    setup(&r);
    eg_driver_t bus = {0}, child = {0}, other = {0};
    fake_t b = {.driver=&bus, .resources=&r, .expected=KEY(EG_RESOURCE_SPI, 1)};
    fake_t c = {.driver=&child, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 11),
                .transaction=true, .leave_open=true};
    fake_t o = {.driver=&other, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 12)};
    assert(eg_driver_start_bus(&bus, &r, 0, "display-bus", &ops, &b) == ESP_OK);
    assert(eg_driver_start_device(&child, &r, 1, "display-one", DEV, &bus, &ops, &c) != ESP_OK);
    assert(child.state == EG_DRIVER_CLEANUP_FAILED && bus.transaction && bus.clients && r.count == 5);
    assert(c.stops == 0 && child.cleanup_error == ESP_ERR_INVALID_STATE);
    assert(eg_driver_start_device(&other, &r, 2, "display-two", DEV, &bus, &ops, &o) != ESP_OK);
    assert(eg_driver_stop(&bus) != ESP_OK);
}

/* Common callbacks must not bypass stale ownership, even for transports
 * which do not yet have their own native SDK checks. */
static void stale_claims(void)
{
    eg_resources_t r;
    setup(&r);
    eg_driver_t bus = {0}, child = {0}, other = {0};
    fake_t b = {.driver=&bus, .resources=&r, .expected=KEY(EG_RESOURCE_SPI, 1)};
    fake_t c = {.driver=&child, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 11)};
    fake_t o = {.driver=&other, .resources=&r, .expected=KEY(EG_RESOURCE_GPIO, 12)};
    assert(eg_driver_start_bus(&bus, &r, 0, "display-bus", &ops, &b) == ESP_OK);
    assert(eg_driver_start_device(&child, &r, 1, "display-one", DEV, &bus, &ops, &c) == ESP_OK);
    const eg_resource_key_t cs = KEY(EG_RESOURCE_GPIO, 11);
    assert(eg_resources_release(&r, 1, &cs, 1));
    assert(eg_resources_claim(&r, 3, &cs, 1));
    assert(!eg_driver_bus_begin(&child));
    assert(eg_driver_stop(&child) == ESP_ERR_INVALID_STATE);
    assert(c.stops == 0 && bus.quarantined && child.state == EG_DRIVER_CLEANUP_FAILED);
    assert(eg_resources_owner(&r, cs) == 3);
    assert(eg_driver_stop(&child) == ESP_ERR_INVALID_STATE && c.stops == 0);

    /* Separate scenario: parent claims disappear while a child is live. */
    setup(&r);
    bus = (eg_driver_t){0};
    child = (eg_driver_t){0};
    assert(eg_driver_start_bus(&bus, &r, 0, "display-bus", &ops, &b) == ESP_OK);
    assert(eg_driver_start_device(&child, &r, 1, "display-one", DEV, &bus, &ops, &c) == ESP_OK);
    const eg_resource_key_t pin = KEY(EG_RESOURCE_GPIO, 4);
    assert(eg_resources_release(&r, 0, &pin, 1));
    assert(!eg_driver_bus_begin(&child));
    assert(eg_driver_start_device(&other, &r, 2, "display-two", DEV, &bus, &ops, &o) != ESP_OK);
    assert(o.starts == 0 && o.stops == 0);
    assert(eg_driver_stop(&child) == ESP_ERR_INVALID_STATE && c.stops == 0);
    assert(bus.quarantined && bus.clients && r.count == 4);
}

static eg_resources_t integration_resources;
static eg_driver_t integration_bus, integration_client;
static fake_t integration_b = {.driver=&integration_bus, .resources=&integration_resources,
    .expected={EG_RESOURCE_I2C, 0}};
static fake_t integration_c = {.driver=&integration_client, .resources=&integration_resources,
    .expected={EG_RESOURCE_KIND_COUNT, 0}, .transaction=true, .start_result=ESP_FAIL,
    .stop_result=ESP_ERR_INVALID_ARG};
static int32_t manager_bus_start(void)
{
    return eg_driver_start_bus(&integration_bus, &integration_resources, 1,
                               "sensor-bus", &ops, &integration_b);
}
static int32_t manager_bus_stop(void) { return eg_driver_stop(&integration_bus); }
static int32_t manager_client_start(void)
{
    return eg_driver_start_device(&integration_client, &integration_resources, 2,
                            "sensor-one", DEV, &integration_bus, &ops, &integration_c);
}
static int32_t manager_client_stop(void) { return eg_driver_stop(&integration_client); }

static void manager_integration(void)
{
    eg_lifecycle_t life;
    setup(&integration_resources);
    const eg_manager_t managers[] = {
        {.id=0, .name="resources", .flags=EG_MANAGER_REQUIRED},
        {.id=1, .name="bus", .flags=EG_MANAGER_BOOT, .dependencies=EG_MANAGER_BIT(0),
         .start=manager_bus_start, .stop=manager_bus_stop},
        {.id=2, .name="client", .flags=EG_MANAGER_BOOT, .dependencies=EG_MANAGER_BIT(1),
         .start=manager_client_start, .stop=manager_client_stop}
    };
    assert(eg_lifecycle_init(&life, managers, 3, NULL));
    assert(eg_lifecycle_boot(&life, false) == EG_BOOT_SAFE);
    assert(life.states[2] == EG_MANAGER_CLEANUP_FAILED);
    assert(life.states[1] == EG_MANAGER_RETAINED && life.states[0] == EG_MANAGER_RETAINED);
    assert(integration_resources.count == 3 && integration_bus.quarantined);
    assert(integration_b.stops == 0 && integration_c.stops == 1);
}

static void denied_policy(void)
{
    eg_resources_t r;
    setup(&r);
    r.policy.gpio &= ~(UINT64_C(1) << 4);
    eg_driver_t bus = {0};
    fake_t b = {.driver=&bus, .resources=&r, .expected=KEY(EG_RESOURCE_SPI, 1)};
    assert(eg_driver_start_bus(&bus, &r, 0, "display-bus", &ops, &b) != ESP_OK);
    assert(r.count == 0 && b.starts == 0);
    /* Artificially fill the registry, without configuring any hardware. */
    setup(&r);
    r.policy.gpio = UINT64_MAX;
    eg_resource_key_t keys[30];
    for (unsigned n = 0; n < 30; ++n) keys[n] = KEY(EG_RESOURCE_GPIO, n + 32);
    assert(eg_resources_claim(&r, 5, keys, 30));
    assert(eg_driver_start_bus(&bus, &r, 0, "display-bus", &ops, &b) != ESP_OK);
    assert(r.count == 30 && b.starts == 0);
    assert(eg_resources_owner(&r, KEY(EG_RESOURCE_SPI, 1)) == EG_RESOURCE_NO_OWNER);
}
#endif

int main(void)
{
    assert(eg_board_init() == ESP_OK);
#if TEST_VERIFIED
    exclusive();
    rollback();
    shared();
    shared_failure();
    abandoned_transaction();
    stale_claims();
    shutdown_failure();
    denied_policy();
    manager_integration();
#else
    eg_resources_t r;
    setup(&r);
    eg_driver_t d = {0};
    fake_t f = {.driver=&d, .resources=&r, .expected=NO_KEY};
    assert(eg_driver_start_device(&d, &r, 0, "status-led", DEV, NULL, &ops, &f) != ESP_OK);
    assert(eg_driver_start_bus(&d, &r, 0, "display-bus", &ops, &f) != ESP_OK);
    assert(!eg_driver_bus_begin(&d) && !eg_driver_bus_end(&d));
    assert(!f.starts && !f.stops && !r.count);
#endif
    return 0;
}
