#include "eg_uart.h"
#include "sdkconfig.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "soc/soc_caps.h"

_Static_assert(EG_UART_RX_BUFFER_BYTES > SOC_UART_FIFO_LEN, "native RX ring must exceed FIFO");

static const eg_driver_ops_t uart_ops;

static bool verified(void)
{
    const eg_board_info_t *board = eg_board_info();
    return board->schema_version == 2 && board->routing_verified;
}

static bool interface_valid(const eg_board_interface_t *i)
{
    if (!i || i->kind != EG_BOARD_UART || i->instance == 0 || i->instance >= SOC_UART_HP_NUM)
        return false;
#ifdef CONFIG_ESP_CONSOLE_UART_NUM
    if (i->instance == CONFIG_ESP_CONSOLE_UART_NUM) return false;
#endif
    return (eg_board_controller_mask(EG_BOARD_UART) & (UINT16_C(1) << i->instance)) &&
           i->rate > 0 && i->rate <= 4000000 &&
           (i->pins.uart.tx != EG_BOARD_NO_PIN || i->pins.uart.rx != EG_BOARD_NO_PIN) &&
           i->pins.uart.tx != i->pins.uart.rx &&
           (i->pins.uart.tx == EG_BOARD_NO_PIN ||
            (eg_board_gpio_output_assignable(i->pins.uart.tx) && GPIO_IS_VALID_OUTPUT_GPIO(i->pins.uart.tx))) &&
           (i->pins.uart.rx == EG_BOARD_NO_PIN ||
            (eg_board_gpio_assignable(i->pins.uart.rx) && GPIO_IS_VALID_GPIO(i->pins.uart.rx)));
}

static bool owns(const eg_driver_t *d, uint8_t kind, uint8_t index)
{
    const eg_resource_key_t key = {kind, index};
    return d->resources && d->owner < EG_RESOURCE_OWNER_LIMIT &&
           eg_resources_owner(d->resources, key) == d->owner;
}

static bool owned(const eg_uart_t *uart)
{
    if (!uart || uart->driver.ops != &uart_ops || uart->driver.context != uart ||
        !verified() || !uart->driver.device || uart->driver.device->kind != EG_BOARD_UART ||
        !interface_valid(uart->driver.interface)) return false;
    const eg_driver_t *d = &uart->driver;
    const eg_board_interface_t *i = d->interface;
    return owns(d, EG_RESOURCE_UART, i->instance) &&
           (i->pins.uart.tx == EG_BOARD_NO_PIN || owns(d, EG_RESOURCE_GPIO, i->pins.uart.tx)) &&
           (i->pins.uart.rx == EG_BOARD_NO_PIN || owns(d, EG_RESOURCE_GPIO, i->pins.uart.rx));
}

static uart_port_t port(const eg_uart_t *uart)
{
    return (uart_port_t)uart->driver.interface->instance;
}

static bool active(const eg_uart_t *uart)
{
    return owned(uart) && uart->driver.state == EG_DRIVER_ACTIVE &&
           uart->installed && uart_is_driver_installed(port(uart));
}

static int native_pin(uint8_t pin)
{
    return pin == EG_BOARD_NO_PIN ? UART_PIN_NO_CHANGE : pin;
}

static esp_err_t start(void *context)
{
    eg_uart_t *uart = context;
    if (!owned(uart) || uart->installed || uart->pins_attempted) return ESP_ERR_INVALID_STATE;
    const uart_port_t p = port(uart);
    /* Never reconfigure or delete an existing native owner. All other native
     * UART access is prohibited by the single-owner-task contract. */
    if (uart_is_driver_installed(p)) return ESP_ERR_INVALID_STATE;
    const eg_board_interface_t *i = uart->driver.interface;
    esp_err_t err = uart_driver_install(p, EG_UART_RX_BUFFER_BYTES, 0, 0, NULL, 0);
    uart->installed = uart_is_driver_installed(p);
    if (err != ESP_OK) return err;
    if (!uart->installed) return ESP_ERR_INVALID_STATE;

    const uart_config_t config = {
        .baud_rate = (int)i->rate, .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .rx_flow_ctrl_thresh = 0,
        .source_clk = UART_SCLK_DEFAULT,
    };
    err = uart_param_config(p, &config);
    if (err != ESP_OK) return err;
    err = uart_set_mode(p, UART_MODE_UART);
    if (err != ESP_OK) return err;
    uint32_t actual = 0;
    err = uart_get_baudrate(p, &actual);
    if (err != ESP_OK) return err;
    const uint32_t delta = actual > i->rate ? actual - i->rate : i->rate - actual;
    /* Conservative 2% tolerance; avoid overflow for a malformed readback. */
    if (!actual || delta > i->rate / 50) return ESP_ERR_NOT_SUPPORTED;

    /* Configure the hardware only after claiming controller/pins and
     * validating framing/rate. A partially routed pin still needs unwind. */
    uart->pins_attempted = true;
    return uart_set_pin(p, native_pin(i->pins.uart.tx), native_pin(i->pins.uart.rx),
                        UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

static esp_err_t reset_pin(uint8_t pin)
{
    if (pin == EG_BOARD_NO_PIN) return ESP_OK;
    /* Native delete disconnects UART signals but does not fully reset pads.
     * In v5.5.2 its released mask is 32-bit; reset also revokes high GPIOs.
     * Reset may briefly enable a pull-up; finish disabled and floating. */
    esp_err_t err = gpio_reset_pin((gpio_num_t)pin);
    if (err == ESP_OK) err = gpio_set_pull_mode((gpio_num_t)pin, GPIO_FLOATING);
    return err;
}

static esp_err_t stop(void *context)
{
    eg_uart_t *uart = context;
    if (!owned(uart) || (uart->pins_attempted && !uart->installed)) return ESP_ERR_INVALID_STATE;
    if (uart->installed) {
        if (!uart_is_driver_installed(port(uart))) return ESP_ERR_INVALID_STATE;
        const esp_err_t err = uart_driver_delete(port(uart));
        if (err != ESP_OK) return err;
        if (uart_is_driver_installed(port(uart))) return ESP_ERR_INVALID_STATE;
        uart->installed = false;
    }
    if (!uart->pins_attempted) return ESP_OK;
    const eg_board_interface_t *i = uart->driver.interface;
    const esp_err_t tx = reset_pin(i->pins.uart.tx);
    const esp_err_t rx = reset_pin(i->pins.uart.rx);
    if (tx != ESP_OK) return tx;
    if (rx != ESP_OK) return rx;
    uart->pins_attempted = false;
    return ESP_OK;
}

static const eg_driver_ops_t uart_ops = {.start=start, .stop=stop};

esp_err_t eg_uart_open(eg_uart_t *uart, eg_resources_t *resources,
                       uint8_t owner, const char *id, const char *driver_id)
{
    if (!uart || !resources || !id || !id[0] || !driver_id || !driver_id[0]) return ESP_ERR_INVALID_ARG;
    if (!verified() || uart->installed || uart->pins_attempted) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *device = eg_board_find_device(id);
    if (!device) return ESP_ERR_NOT_FOUND;
    size_t count;
    const eg_board_interface_t *interfaces = eg_board_interfaces(&count);
    if (device->kind != EG_BOARD_UART || !interfaces || device->interface_index >= count ||
        !interface_valid(&interfaces[device->interface_index])) return ESP_ERR_INVALID_ARG;
    return eg_driver_start_device(&uart->driver, resources, owner, id, driver_id, NULL, &uart_ops, uart);
}

esp_err_t eg_uart_close(eg_uart_t *uart)
{
    if (!uart) return ESP_ERR_INVALID_ARG;
    if (uart->driver.state != EG_DRIVER_IDLE &&
        (uart->driver.ops != &uart_ops || uart->driver.context != uart)) return ESP_ERR_INVALID_STATE;
    if (uart->driver.state == EG_DRIVER_ACTIVE) {
        /* Let the common stop path permanently retain uncertain ownership. */
        if (!active(uart)) return eg_driver_stop(&uart->driver);
        if (uart->driver.interface->pins.uart.tx != EG_BOARD_NO_PIN) {
            const esp_err_t err = uart_wait_tx_done(port(uart), 0);
            if (err != ESP_OK) return err; /* keep active for explicit wait/retry */
        }
    }
    return eg_driver_stop(&uart->driver);
}

static TickType_t wait_ticks(unsigned ms)
{
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    return ms && !ticks ? 1 : ticks;
}

esp_err_t eg_uart_read(eg_uart_t *uart, uint8_t *data, size_t capacity,
                       size_t *received, unsigned ms)
{
    if (!received) return ESP_ERR_INVALID_ARG;
    *received = 0;
    if (!data || !capacity || capacity > EG_UART_MAX_TRANSFER || ms > EG_UART_MAX_TIMEOUT_MS)
        return ESP_ERR_INVALID_ARG;
    if (!active(uart)) return ESP_ERR_INVALID_STATE;
    if (uart->driver.interface->pins.uart.rx == EG_BOARD_NO_PIN) return ESP_ERR_NOT_SUPPORTED;
    /* A single finite wait for one byte avoids the SDK restarting its timer
     * for each chunk when waiting for an entire application buffer. */
    int n = uart_read_bytes(port(uart), data, 1, wait_ticks(ms));
    if (n < 0 || n > 1) return ESP_FAIL;
    if (!n) return ESP_ERR_TIMEOUT;
    *received = 1;
    if (capacity > 1) {
        n = uart_read_bytes(port(uart), data + 1, (uint32_t)(capacity - 1), 0);
        if (n < 0 || (size_t)n > capacity - 1) return ESP_FAIL;
        *received += (size_t)n;
    }
    return ESP_OK;
}

esp_err_t eg_uart_write(eg_uart_t *uart, const uint8_t *data, size_t length,
                        size_t *accepted)
{
    if (!accepted) return ESP_ERR_INVALID_ARG;
    *accepted = 0;
    if (!data || !length || length > EG_UART_MAX_TRANSFER) return ESP_ERR_INVALID_ARG;
    if (!active(uart)) return ESP_ERR_INVALID_STATE;
    if (uart->driver.interface->pins.uart.tx == EG_BOARD_NO_PIN) return ESP_ERR_NOT_SUPPORTED;
    const int n = uart_tx_chars(port(uart), (const char *)data, (uint32_t)length);
    if (n < 0 || (size_t)n > length) return ESP_FAIL;
    *accepted = (size_t)n;
    return ESP_OK;
}

esp_err_t eg_uart_wait_tx_done(eg_uart_t *uart, unsigned ms)
{
    if (ms > EG_UART_MAX_TIMEOUT_MS) return ESP_ERR_INVALID_ARG;
    if (!active(uart)) return ESP_ERR_INVALID_STATE;
    if (uart->driver.interface->pins.uart.tx == EG_BOARD_NO_PIN) return ESP_ERR_NOT_SUPPORTED;
    return uart_wait_tx_done(port(uart), wait_ticks(ms));
}
