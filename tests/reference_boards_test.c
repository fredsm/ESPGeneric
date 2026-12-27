#include "eg_board.h"
#include "eg_driver.h"
#include "eg_build_capabilities.h"
#include <assert.h>
#include <string.h>

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#define RADIO (EG_CAP_WIFI | EG_CAP_BLE)
#define NATIVE_ETH 0
#define SILICON_PINS (((UINT64_C(1) << 49) - 1) & ~(UINT64_C(0xf) << 22))
#define UART_PORT 1
#define INPUT_PIN 4
#else
#define TARGET "esp32p4"
#define RADIO 0
#define NATIVE_ETH EG_CAP_ETHERNET_MAC
#define SILICON_PINS ((UINT64_C(1) << 55) - 1)
#define UART_PORT 2
#define INPUT_PIN 6
#endif
#define TRANSPORTS (EG_CAP_GPIO | EG_CAP_I2C | EG_CAP_SPI | EG_CAP_UART)
static const eg_platform_info_t platform = {
    .target = TARGET, .silicon_gpio_mask = SILICON_PINS,
    .capabilities = RADIO | NATIVE_ETH | TRANSPORTS | EG_CAP_PSRAM,
};
const eg_platform_info_t *eg_platform_info(void) { return &platform; }
bool eg_platform_gpio_exists(unsigned gpio)
{
    return gpio < 64 && (platform.silicon_gpio_mask & (UINT64_C(1) << gpio)) != 0;
}

#if TEST_BOUND && TEST_SELECTED
/* Exercise simultaneous real board bindings through the actual common
 * lifecycle. Callbacks are intentionally simulated: no SDK/hardware I/O. */
typedef struct { unsigned starts, stops; } counters_t;
static esp_err_t start_count(void *arg) { ++((counters_t *)arg)->starts; return ESP_OK; }
static esp_err_t stop_count(void *arg) { ++((counters_t *)arg)->stops; return ESP_OK; }
static const eg_driver_ops_t ops = {.start=start_count, .stop=stop_count};

static void integrated_bindings(void)
{
    eg_resources_t r;
    const eg_board_info_t *b = eg_board_info();
    const eg_resource_policy_t policy = {
        .gpio = eg_resources_gpio_policy(platform.silicon_gpio_mask, b->assignable_gpio_mask,
                                         b->reserved_gpio_mask, b->routing_verified),
        .controllers = {
            [EG_RESOURCE_I2C-1] = eg_board_controller_mask(EG_BOARD_I2C),
            [EG_RESOURCE_SPI-1] = eg_board_controller_mask(EG_BOARD_SPI),
            [EG_RESOURCE_UART-1] = eg_board_controller_mask(EG_BOARD_UART),
        },
    };
    eg_resources_init(&r, &policy);
    eg_driver_t gpio = {0}, i2c = {0}, spi = {0}, slot = {0}, uart = {0}, duplicate = {0};
    counters_t counts = {0};
    assert(eg_driver_start_device(&gpio, &r, 0, "header-input", "gpio", NULL, &ops, &counts) == ESP_OK);
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    assert(eg_driver_start_bus(&i2c, &r, 1, "header-i2c", &ops, &counts) == ESP_OK);
    assert(eg_driver_start_device(&duplicate, &r, 1, "audio-codec-control", "i2c", &i2c,
                                  &ops, &counts) == ESP_ERR_NOT_FOUND);
#else
    eg_driver_t codec = {0};
    assert(eg_driver_start_bus(&i2c, &r, 1, "board-i2c", &ops, &counts) == ESP_OK);
    assert(eg_driver_start_device(&codec, &r, 2, "audio-codec-control", "i2c", &i2c, &ops, &counts) == ESP_OK);
    assert(eg_driver_stop(&i2c) == ESP_ERR_INVALID_STATE);
#endif
    assert(eg_driver_start_bus(&spi, &r, 3, "header-spi", &ops, &counts) == ESP_OK);
    assert(eg_driver_start_device(&slot, &r, 4, "header-spi-slot", "spi", &spi, &ops, &counts) == ESP_OK);
    assert(eg_driver_start_device(&uart, &r, 5, "header-uart-slot", "uart", NULL, &ops, &counts) == ESP_OK);
    assert(r.count == 12); /* 9 GPIOs + 3 controllers; I2C address has no private GPIO. */
    assert(eg_driver_start_device(&duplicate, &r, 5, "header-uart-slot", "uart", NULL,
                                  &ops, &counts) == ESP_ERR_INVALID_STATE);
    assert(eg_driver_start_device(&duplicate, &r, 6, "header-spi-slot", "spi", &spi,
                                  &ops, &counts) == ESP_ERR_INVALID_STATE);
    const eg_resource_key_t forbidden = {EG_RESOURCE_GPIO, 0};
    assert(!eg_resources_claim(&r, 6, &forbidden, 1));
    assert(eg_driver_bus_begin(&slot));
    assert(eg_driver_stop(&slot) == ESP_ERR_INVALID_STATE);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    assert(eg_driver_bus_begin(&codec) && eg_driver_bus_end(&codec));
#endif
    assert(eg_driver_bus_end(&slot));
    assert(eg_driver_stop(&spi) == ESP_ERR_INVALID_STATE);
    assert(eg_driver_stop(&uart) == ESP_OK);
    assert(eg_driver_stop(&slot) == ESP_OK && eg_driver_stop(&spi) == ESP_OK);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    assert(eg_driver_stop(&codec) == ESP_OK);
#endif
    assert(eg_driver_stop(&i2c) == ESP_OK && eg_driver_stop(&gpio) == ESP_OK);
    assert(r.count == 0 && counts.starts == counts.stops);
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    assert(counts.starts == 5);
#else
    assert(counts.starts == 6);
#endif
    assert(eg_driver_start_device(&gpio, &r, 0, "header-input", "gpio", NULL, &ops, &counts) == ESP_OK);
    assert(eg_driver_stop(&gpio) == ESP_OK && !r.count);
}
#endif

int main(void)
{
    assert(eg_board_init() == ESP_OK);
    const eg_board_info_t *board = eg_board_info();
    assert(board->routing_verified == TEST_BOUND);
    uint32_t declared = eg_board_declared_capabilities();
    uint32_t compiled = eg_build_compiled_capabilities();
    assert(declared == (RADIO | (TEST_BOUND ? (TRANSPORTS | NATIVE_ETH) : 0)));
    assert(compiled == (TEST_SELECTED ? (TRANSPORTS | EG_CAP_DIAGNOSTICS) : 0));
    eg_capabilities_t caps;
    assert(sizeof(caps) == 16);
    assert(eg_capabilities_init(&caps, platform.capabilities, declared, compiled));
    assert(caps.ready == 0); /* declaring and linking are never activation */
    assert(eg_capabilities_set_ready(&caps, TRANSPORTS, true) == (TEST_BOUND && TEST_SELECTED));
    if (TEST_BOUND && TEST_SELECTED) {
        assert(caps.ready == TRANSPORTS);
        assert(eg_capabilities_set_ready(&caps, TRANSPORTS, false));
    }
    assert(caps.ready == 0);
    if (TEST_BOUND) {
        assert(eg_board_controller_mask(EG_BOARD_I2C) == 1u);
        assert(eg_board_controller_mask(EG_BOARD_SPI) == 2u);
        assert(eg_board_controller_mask(EG_BOARD_UART) == (1u << UART_PORT));
        const eg_board_device_t *input = eg_board_find_device("header-input");
        assert(input && input->kind == EG_BOARD_GPIO && input->config.gpio.pin == INPUT_PIN);
        assert(!eg_board_gpio_output_assignable(INPUT_PIN));
        assert(eg_board_gpio_assignable(INPUT_PIN));
        assert(!eg_board_gpio_assignable(0));
        assert(!eg_board_gpio_assignable(38));
        assert(eg_board_find_interface("header-uart")->instance == UART_PORT);
    } else {
        assert(!eg_board_controller_mask(EG_BOARD_UART));
        assert(!eg_board_find_device("header-input"));
    }
#if TEST_BOUND && TEST_SELECTED
    integrated_bindings();
#endif
    return 0;
}
