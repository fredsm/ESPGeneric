#include "eg_board.h"
#include "eg_build_capabilities.h"
#include <assert.h>
#include <string.h>

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#define RADIO (EG_CAP_WIFI | EG_CAP_BLE)
#define SILICON_PINS (((UINT64_C(1) << 49) - 1) & ~(UINT64_C(0xf) << 22))
#define UART_PORT 1
#define INPUT_PIN 4
#else
#define TARGET "esp32p4"
#define RADIO 0
#define SILICON_PINS ((UINT64_C(1) << 55) - 1)
#define UART_PORT 2
#define INPUT_PIN 6
#endif
#define TRANSPORTS (EG_CAP_GPIO | EG_CAP_I2C | EG_CAP_SPI | EG_CAP_UART)
static const eg_platform_info_t platform = {
    .target = TARGET, .silicon_gpio_mask = SILICON_PINS,
    .capabilities = RADIO | TRANSPORTS | EG_CAP_PSRAM,
};
const eg_platform_info_t *eg_platform_info(void) { return &platform; }
bool eg_platform_gpio_exists(unsigned gpio)
{
    return gpio < 64 && (platform.silicon_gpio_mask & (UINT64_C(1) << gpio)) != 0;
}

int main(void)
{
    assert(eg_board_init() == ESP_OK);
    const eg_board_info_t *board = eg_board_info();
    assert(board->routing_verified == TEST_BOUND);
    uint32_t declared = eg_board_declared_capabilities();
    uint32_t compiled = eg_build_compiled_capabilities();
    assert(declared == (RADIO | (TEST_BOUND ? TRANSPORTS : 0)));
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
    return 0;
}
