#include "eg_gpio.h"
#include "driver/gpio.h"
#include <string.h>

#define DRIVER_ID "gpio"

static bool valid_device(const eg_board_device_t *device)
{
    if (!device || device->kind != EG_BOARD_GPIO || !device->driver ||
        strcmp(device->driver, DRIVER_ID) != 0 ||
        device->interface_index != EG_BOARD_NO_INTERFACE) return false;
    const unsigned pin = device->config.gpio.pin;
    if (!eg_board_gpio_assignable(pin) || !GPIO_IS_VALID_GPIO(pin) ||
        device->config.gpio.output > 1 || device->config.gpio.active_low > 1)
        return false;
    if (device->config.gpio.output)
        return eg_board_gpio_output_assignable(pin) && GPIO_IS_VALID_OUTPUT_GPIO(pin) &&
               device->config.gpio.initial <= 1 && device->config.gpio.pull == EG_BOARD_PULL_NONE;
    return device->config.gpio.initial == EG_BOARD_NO_LEVEL &&
           device->config.gpio.pull <= EG_BOARD_PULL_DOWN;
}

static bool owned(const eg_gpio_t *gpio)
{
    if (!gpio || !gpio->driver.resources || !valid_device(gpio->driver.device)) return false;
    const eg_resource_key_t key = {EG_RESOURCE_GPIO, gpio->driver.device->config.gpio.pin};
    return eg_resources_owner(gpio->driver.resources, key) == gpio->driver.owner &&
           gpio->driver.owner < EG_RESOURCE_OWNER_LIMIT;
}

static esp_err_t configure(const eg_board_device_t *device, gpio_mode_t mode)
{
    const gpio_config_t config = {
        .pin_bit_mask = UINT64_C(1) << device->config.gpio.pin,
        .mode = mode,
        .pull_up_en = mode == GPIO_MODE_INPUT && device->config.gpio.pull == EG_BOARD_PULL_UP
            ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = mode == GPIO_MODE_INPUT && device->config.gpio.pull == EG_BOARD_PULL_DOWN
            ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&config);
}

static esp_err_t start_gpio(void *context)
{
    const eg_gpio_t *gpio = context;
    if (!owned(gpio)) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *device = gpio->driver.device;
    if (!device->config.gpio.output) return configure(device, GPIO_MODE_INPUT);

    /* Route GPIO while output is disabled, preload the physical level, then
     * enable output. Never drive an implicit default or invert initial level. */
    esp_err_t err = configure(device, GPIO_MODE_DISABLE);
    if (err != ESP_OK) return err;
    const gpio_num_t pin = (gpio_num_t)device->config.gpio.pin;
    err = gpio_set_level(pin, device->config.gpio.initial);
    if (err != ESP_OK) return err;
    return gpio_set_direction(pin, GPIO_MODE_OUTPUT);
}

static esp_err_t stop_gpio(void *context)
{
    const eg_gpio_t *gpio = context;
    if (!owned(gpio)) return ESP_ERR_INVALID_STATE;
    /* Avoid gpio_reset_pin(): its SDK default enables a pull-up. */
    return configure(gpio->driver.device, GPIO_MODE_DISABLE);
}

static const eg_driver_ops_t ops = {.start=start_gpio, .stop=stop_gpio};

esp_err_t eg_gpio_open(eg_gpio_t *gpio, eg_resources_t *resources,
                       uint8_t owner, const char *device_id)
{
    if (!gpio || !resources || !device_id || !device_id[0]) return ESP_ERR_INVALID_ARG;
    if (!eg_board_info()->routing_verified || eg_board_info()->schema_version != 2)
        return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *device = eg_board_find_device(device_id);
    if (!device) return ESP_ERR_NOT_FOUND;
    if (!valid_device(device)) return ESP_ERR_INVALID_ARG;
    return eg_driver_start_device(&gpio->driver, resources, owner, device_id, DRIVER_ID,
                                  NULL, &ops, gpio);
}

esp_err_t eg_gpio_close(eg_gpio_t *gpio)
{
    if (!gpio) return ESP_ERR_INVALID_ARG;
    if (gpio->driver.state != EG_DRIVER_IDLE &&
        (gpio->driver.ops != &ops || gpio->driver.context != gpio)) return ESP_ERR_INVALID_STATE;
    return eg_driver_stop(&gpio->driver);
}

static bool active_owned(const eg_gpio_t *gpio)
{
    return gpio && gpio->driver.state == EG_DRIVER_ACTIVE &&
           gpio->driver.ops == &ops && gpio->driver.context == gpio && owned(gpio);
}

esp_err_t eg_gpio_read(const eg_gpio_t *gpio, bool *active)
{
    if (!active) return ESP_ERR_INVALID_ARG;
    if (!active_owned(gpio)) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *device = gpio->driver.device;
    if (device->config.gpio.output) return ESP_ERR_INVALID_STATE;
    const int level = gpio_get_level((gpio_num_t)device->config.gpio.pin);
    if (level != 0 && level != 1) return ESP_FAIL;
    *active = (level != 0) != (device->config.gpio.active_low != 0);
    return ESP_OK;
}

esp_err_t eg_gpio_write(eg_gpio_t *gpio, bool active)
{
    if (!active_owned(gpio)) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *device = gpio->driver.device;
    if (!device->config.gpio.output) return ESP_ERR_INVALID_STATE;
    const bool level = active != (device->config.gpio.active_low != 0);
    return gpio_set_level((gpio_num_t)device->config.gpio.pin, level);
}
