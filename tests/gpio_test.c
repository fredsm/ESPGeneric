#include "eg_gpio.h"
#include "eg_platform.h"
#include "driver/gpio.h"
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

enum { CONFIG, LEVEL, DIRECTION, READ };
typedef struct { int action, pin, value, up, down; } call_t;
static call_t calls[32];
static unsigned count;
static uint32_t fail_mask;
static int input_level;
static eg_resources_t resources;

static esp_err_t record(call_t call)
{
    assert(count < 32);
    assert(eg_resources_owner(&resources, (eg_resource_key_t){EG_RESOURCE_GPIO, (uint8_t)call.pin})
           != EG_RESOURCE_NO_OWNER); /* every SDK access must hold a claim */
    calls[count] = call;
    return (fail_mask & (UINT32_C(1) << count++)) ? ESP_FAIL : ESP_OK;
}

esp_err_t gpio_config(const gpio_config_t *config)
{
    unsigned pin = 0;
    while (pin < 55 && config->pin_bit_mask != (UINT64_C(1) << pin)) ++pin;
    assert(pin < 55 && config->intr_type == GPIO_INTR_DISABLE);
    return record((call_t){CONFIG, (int)pin, config->mode, config->pull_up_en, config->pull_down_en});
}
esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    assert(level <= 1);
    return record((call_t){LEVEL, pin, (int)level, 0, 0});
}
esp_err_t gpio_set_direction(gpio_num_t pin, gpio_mode_t mode)
{
    return record((call_t){DIRECTION, pin, mode, 0, 0});
}
int gpio_get_level(gpio_num_t pin)
{
    return record((call_t){READ,pin,0,0,0}) == ESP_OK ? input_level : -1;
}

static void setup(void)
{
    const eg_resource_policy_t policy = {.gpio=eg_board_info()->assignable_gpio_mask};
    eg_resources_init(&resources, &policy);
    count = 0;
    fail_mask = 0;
}

#if TEST_BOUND
static void logical_io(void)
{
    setup();
    eg_gpio_t led = {0}, button = {0}, other = {0}, high = {0};
    bool active = true;
    assert(eg_gpio_read(&led, &active) == ESP_ERR_INVALID_STATE && active);
    assert(eg_gpio_write(&led, true) == ESP_ERR_INVALID_STATE);
    assert(eg_gpio_open(&led, &resources, 1, "missing") == ESP_ERR_NOT_FOUND);
    assert(eg_gpio_open(&led, &resources, 1, "foreign-pin") == ESP_ERR_INVALID_ARG);
    assert(!count && !resources.count);
    assert(eg_gpio_open(&led, &resources, 1, "status-led") == ESP_OK);
    assert(count == 3 && resources.count == 1);
    assert(calls[0].action == CONFIG && calls[0].pin == 9 &&
           calls[0].value == GPIO_MODE_DISABLE && !calls[0].up && !calls[0].down);
    assert(calls[1].action == LEVEL && calls[1].value == 1); /* initial physical high */
    assert(calls[2].action == DIRECTION && calls[2].value == GPIO_MODE_OUTPUT);
    assert(eg_gpio_open(&other, &resources, 1, "status-led") != ESP_OK && count == 3);
    assert(eg_gpio_open(&other, &resources, 2, "status-led") != ESP_OK && count == 3);
    assert(eg_gpio_read(&led, &active) != ESP_OK && count == 3 && active);
    assert(eg_gpio_write(&led, true) == ESP_OK && calls[3].action == LEVEL && calls[3].value == 0);
    assert(eg_gpio_write(&led, false) == ESP_OK && calls[4].value == 1);
    assert(eg_gpio_open(&button, &resources, 2, "user-button") == ESP_OK);
    assert(calls[5].action == CONFIG && calls[5].pin == 10 &&
           calls[5].value == GPIO_MODE_INPUT && calls[5].up && !calls[5].down);
    assert(eg_gpio_write(&button, true) != ESP_OK && count == 6);
    input_level = 0;
    assert(eg_gpio_read(&button, &active) == ESP_OK && active);
    input_level = 1;
    assert(eg_gpio_read(&button, &active) == ESP_OK && !active);
    input_level = -1;
    assert(eg_gpio_read(&button, &active) == ESP_FAIL && !active);
    assert(eg_gpio_open(&high, &resources, 2, "active-high") == ESP_OK);
    assert(calls[10].action == LEVEL && calls[10].value == 0);
    assert(eg_gpio_write(&high, true) == ESP_OK && calls[12].value == 1);
    assert(eg_gpio_write(&high, false) == ESP_OK && calls[13].value == 0);
    assert(eg_gpio_close(&high) == ESP_OK);
    assert(eg_gpio_close(&button) == ESP_OK);
    assert(eg_gpio_close(&led) == ESP_OK && resources.count == 0);
    assert(calls[16].action == CONFIG && calls[16].value == GPIO_MODE_DISABLE &&
           !calls[16].up && !calls[16].down);
    assert(eg_gpio_close(&led) == ESP_OK && count == 17);
    assert(eg_gpio_write(&led, true) != ESP_OK && count == 17);
    assert(eg_gpio_open(&led, &resources, 1, "status-led") == ESP_OK);
    assert(eg_gpio_close(&led) == ESP_OK && !resources.count);
}

static void rollback(void)
{
    for (unsigned step = 0; step < 3; ++step) {
        setup();
        eg_gpio_t led = {0};
        fail_mask = UINT32_C(1) << step;
        assert(eg_gpio_open(&led, &resources, 3, "status-led") == ESP_FAIL);
        assert(count == step + 2 && led.driver.state == EG_DRIVER_FAILED && !resources.count);
        assert(calls[count-1].action == CONFIG && calls[count-1].value == GPIO_MODE_DISABLE);
        assert(eg_gpio_close(&led) == ESP_OK && count == step + 2);
    }
    setup();
    eg_gpio_t led = {0}, other = {0};
    fail_mask = (UINT32_C(1) << 1) | (UINT32_C(1) << 2); /* level then cleanup fail */
    assert(eg_gpio_open(&led, &resources, 3, "status-led") == ESP_FAIL);
    assert(led.driver.state == EG_DRIVER_CLEANUP_FAILED && resources.count == 1 && count == 3);
    assert(eg_gpio_close(&led) == ESP_FAIL && count == 3);
    assert(eg_gpio_write(&led, true) != ESP_OK && count == 3);
    assert(eg_gpio_open(&other, &resources, 3, "status-led") != ESP_OK && count == 3);
}

static void ownership_and_write_failure(void)
{
    setup();
    eg_gpio_t led = {0}, denied = {0};
    resources.policy.gpio &= ~(UINT64_C(1) << 10);
    assert(eg_gpio_open(&denied, &resources, 1, "user-button") != ESP_OK && !count);
    assert(eg_gpio_open(&led, &resources, 1, "status-led") == ESP_OK);
    fail_mask = UINT32_C(1) << 3;
    assert(eg_gpio_write(&led, false) == ESP_FAIL && count == 4 && resources.count == 1);
    assert(led.driver.state == EG_DRIVER_ACTIVE);
    assert(eg_gpio_write(&led, true) == ESP_OK && count == 5);
    fail_mask = UINT32_C(1) << 5;
    assert(eg_gpio_close(&led) == ESP_FAIL && count == 6);
    assert(led.driver.state == EG_DRIVER_CLEANUP_FAILED && resources.count == 1);
    assert(eg_gpio_close(&led) == ESP_FAIL && count == 6);
}

static void stale_claim(void)
{
    setup();
    eg_gpio_t led = {0};
    assert(eg_gpio_open(&led, &resources, 1, "status-led") == ESP_OK);
    /* Deliberate breach of the registry contract: driver must nevertheless
     * not touch a pin whose claim has been transferred. No SDK I/O afterwards. */
    const eg_resource_key_t key = {EG_RESOURCE_GPIO, 9};
    assert(eg_resources_release(&resources, 1, &key, 1));
    assert(eg_resources_claim(&resources, 2, &key, 1));
    assert(eg_gpio_write(&led, false) == ESP_ERR_INVALID_STATE && count == 3);
    assert(eg_gpio_close(&led) == ESP_ERR_INVALID_STATE && count == 3);
    assert(eg_resources_owner(&resources, key) == 2);
}
#endif

int main(void)
{
    assert(eg_board_init() == ESP_OK);
#if TEST_BOUND
    logical_io();
    rollback();
    ownership_and_write_failure();
    stale_claim();
#else
    setup();
    eg_gpio_t gpio = {0};
    bool active = false;
    assert(eg_gpio_open(&gpio, &resources, 1, "status-led") == ESP_ERR_INVALID_STATE);
    assert(eg_gpio_read(&gpio, &active) == ESP_ERR_INVALID_STATE);
    assert(eg_gpio_write(&gpio, true) == ESP_ERR_INVALID_STATE);
    assert(eg_gpio_close(&gpio) == ESP_OK);
    assert(!count && !resources.count);
#endif
    return 0;
}
