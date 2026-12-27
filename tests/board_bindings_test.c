#include "eg_board.h"
#include "eg_platform.h"
#include "sdkconfig.h"
#include <assert.h>
#include <string.h>

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform = {
    .target = TARGET, .silicon_gpio_mask = (UINT64_C(1) << 55) - 1,
    .capabilities = EG_CAP_WIFI | EG_CAP_SPI | EG_CAP_I2C | EG_CAP_UART | EG_CAP_SDMMC,
};
const eg_platform_info_t *eg_platform_info(void) { return &platform; }
bool eg_platform_gpio_exists(unsigned gpio) { return gpio < 55; }

int main(void)
{
    size_t n;
    assert(eg_board_init() == ESP_OK);
    assert(eg_board_info()->schema_version == TEST_VERSION);
    assert(!eg_board_gpio_assignable(64));
    assert(!eg_board_gpio_output_assignable(100));
    assert(!eg_board_find_device(NULL));
    assert(!eg_board_find_interface("missing"));
    assert(!eg_board_controller_mask(EG_BOARD_GPIO));
#if TEST_BOUND == 2 || TEST_BOUND == 3
    const eg_board_interface_t *buses = eg_board_interfaces(&n);
    assert(buses && n == 1 && buses[0].kind == EG_BOARD_SDMMC);
    assert(eg_board_devices(&n) && n == 1);
    assert(eg_board_controller_mask(EG_BOARD_SDMMC) == (TEST_BOUND == 2 ? 2 : 1));
    assert(eg_board_declared_capabilities() & EG_CAP_SDMMC);
    assert(eg_board_find_device("sd-slot")->kind == EG_BOARD_SDMMC);
    assert((buses[0].pins.sdmmc.d1 == EG_BOARD_NO_PIN) == (TEST_BOUND == 3));
#elif TEST_BOUND
    const eg_board_interface_t *buses = eg_board_interfaces(&n);
    assert(buses && n == 3);
    assert(eg_board_devices(&n) && n == 5);
    assert(eg_board_controller_mask(EG_BOARD_I2C) == 1);
    assert(eg_board_controller_mask(EG_BOARD_SPI) == 2);
    assert(eg_board_controller_mask(EG_BOARD_UART) == 2);
    const eg_board_device_t *sensor = eg_board_find_device("sensor-one");
    assert(sensor && sensor->config.i2c.address == 66);
    assert(&buses[sensor->interface_index] == eg_board_find_interface("sensor-bus"));
    assert(eg_board_find_interface("display-bus")->pins.spi.miso == 6);
    const eg_board_device_t *led = eg_board_find_device("status-led");
    assert(led && led->interface_index == EG_BOARD_NO_INTERFACE);
    assert(led->config.gpio.output && led->config.gpio.initial == 0);
    const eg_board_device_t *button = eg_board_find_device("user-button");
    assert(button && button->config.gpio.initial == EG_BOARD_NO_LEVEL);
    assert(eg_board_gpio_assignable(10) && !eg_board_gpio_output_assignable(10));
    assert(eg_board_gpio_output_assignable(9));
#else
    assert(!eg_board_interfaces(&n) && n == 0);
    assert(!eg_board_devices(&n) && n == 0);
    assert(!eg_board_controller_mask(EG_BOARD_I2C));
    assert(!eg_board_controller_mask(EG_BOARD_SPI));
    assert(!eg_board_controller_mask(EG_BOARD_UART));
    assert(!eg_board_controller_mask(EG_BOARD_SDMMC));
    assert(!eg_board_gpio_assignable(9));
#endif
    return 0;
}
