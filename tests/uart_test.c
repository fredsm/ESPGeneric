#include "eg_uart.h"
#include "eg_platform.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "sdkconfig.h"
#include <assert.h>
#include <string.h>

#if defined(CONFIG_IDF_TARGET_ESP32P4)
#define TARGET "esp32p4"
#define AUX 4
#else
#define TARGET "esp32s3"
#define AUX 2
#endif
#define KEY(k, n) ((eg_resource_key_t){k, n})
static const eg_platform_info_t platform = {
    .target = TARGET, .silicon_gpio_mask = (UINT64_C(1) << 55) - 1,
    .capabilities = EG_CAP_WIFI | EG_CAP_SPI | EG_CAP_I2C | EG_CAP_UART,
};
const eg_platform_info_t *eg_platform_info(void) { return &platform; }
bool eg_platform_gpio_exists(unsigned gpio) { return gpio < 55; }

static eg_resources_t resources;
static struct {
    bool installed, configured, mode, routed, busy;
    unsigned rate;
} ports[5];
static unsigned calls, installs, deletes, pinsets, resets, floats, reads, writes, waits;
static bool reset_seen[55], floating[55];
static int fail_pin = -1, fail_float = -1;
static esp_err_t fail_install, fail_config, fail_mode, fail_rate, fail_route, fail_delete, fail_wait;
static bool partial_install, sticky_delete;
static int rate_delta, read_first = 1, read_rest = 2, write_count = 1;
static TickType_t first_wait, rest_wait, last_wait;

static void assert_owned(int p)
{
    assert(p == 1 || p == AUX);
    uint8_t owner = eg_resources_owner(&resources, KEY(EG_RESOURCE_UART, p));
    assert(owner != EG_RESOURCE_NO_OWNER);
    if (p == 1) {
        assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO, 7)) == owner);
        assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO, 8)) == owner);
    } else {
        assert(eg_resources_owner(&resources, KEY(EG_RESOURCE_GPIO, TEST_AUX_RX ? 40 : 39)) == owner);
    }
}
bool uart_is_driver_installed(int p)
{
    assert(p == 1 || p == AUX);
    return ports[p].installed;
}
esp_err_t uart_driver_install(int p, int rx, int tx, int queues, void *q, int flags)
{
    ++calls; ++installs;
    assert_owned(p);
    assert(!ports[p].installed && rx == EG_UART_RX_BUFFER_BYTES && !tx && !queues && !q && !flags);
    if (fail_install && !partial_install) return fail_install;
    memset(&ports[p], 0, sizeof(ports[p]));
    ports[p].installed = true;
    return fail_install;
}
esp_err_t uart_param_config(int p, const uart_config_t *c)
{
    ++calls; assert_owned(p);
    assert(ports[p].installed && !ports[p].routed);
    assert(c->baud_rate == (p == 1 ? 115200 : 9600) &&
           c->data_bits == UART_DATA_8_BITS && c->parity == UART_PARITY_DISABLE &&
           c->stop_bits == UART_STOP_BITS_1 && c->flow_ctrl == UART_HW_FLOWCTRL_DISABLE &&
           c->rx_flow_ctrl_thresh == 0 && c->source_clk == UART_SCLK_DEFAULT);
    if (fail_config) return fail_config;
    ports[p].rate = (unsigned)c->baud_rate;
    ports[p].configured = true; return ESP_OK;
}
esp_err_t uart_set_mode(int p, uart_mode_t m)
{
    ++calls; assert_owned(p);
    assert(ports[p].configured && m == UART_MODE_UART);
    if (fail_mode) return fail_mode;
    ports[p].mode = true; return ESP_OK;
}
esp_err_t uart_get_baudrate(int p, uint32_t *rate)
{
    ++calls; assert_owned(p);
    assert(ports[p].mode && !ports[p].routed);
    if (fail_rate) return fail_rate;
    *rate = ports[p].rate + rate_delta;
    return ESP_OK;
}
esp_err_t uart_set_pin(int p, int tx, int rx, int rts, int cts)
{
    ++calls; ++pinsets; assert_owned(p);
    assert(ports[p].mode && !ports[p].routed);
    assert(tx == (p == 1 ? 7 : TEST_AUX_RX ? -1 : 39));
    assert(rx == (p == 1 ? 8 : TEST_AUX_RX ? 40 : -1));
    assert(rts == -1 && cts == -1);
    ports[p].routed = true; /* allow partial routing on failure */
    return fail_route;
}
esp_err_t uart_driver_delete(int p)
{
    ++calls; ++deletes; assert_owned(p);
    assert(ports[p].installed && !ports[p].busy);
    if (fail_delete) return fail_delete;
    if (!sticky_delete) ports[p].installed = false;
    return ESP_OK;
}
esp_err_t gpio_reset_pin(gpio_num_t pin)
{
    ++calls; ++resets;
    assert(pin == 7 || pin == 8 || pin == 39 || pin == 40);
    int p = pin < 39 ? 1 : AUX;
    assert_owned(p); assert(!ports[p].installed);
    if (pin == fail_pin) return ESP_FAIL;
    reset_seen[pin] = true; floating[pin] = false;
    return ESP_OK;
}
esp_err_t gpio_set_pull_mode(gpio_num_t pin, gpio_pull_mode_t mode)
{
    ++calls; ++floats;
    assert_owned(pin < 39 ? 1 : AUX);
    assert(reset_seen[pin] && mode == GPIO_FLOATING);
    if (pin == fail_float) return ESP_FAIL;
    floating[pin] = true; return ESP_OK;
}
int uart_read_bytes(int p, void *data, uint32_t length, TickType_t ticks)
{
    ++calls; ++reads; assert_owned(p);
    assert(ports[p].installed && ports[p].routed);
    assert(p == 1 || TEST_AUX_RX);
    int n;
    if (length == 1 && reads % 2 == 1) {
        first_wait = ticks; n = read_first;
    } else {
        rest_wait = ticks; assert(ticks == 0); n = read_rest;
    }
    if (n > 0 && (uint32_t)n <= length) memset(data, 0xa5, (size_t)n);
    return n;
}
int uart_tx_chars(int p, const char *data, uint32_t len)
{
    ++calls; ++writes; assert_owned(p);
    assert(ports[p].routed && (p == 1 || !TEST_AUX_RX) && data && len <= EG_UART_MAX_TRANSFER);
    if (write_count > 0 && (uint32_t)write_count <= len) ports[p].busy = true;
    return write_count;
}
esp_err_t uart_wait_tx_done(int p, TickType_t ticks)
{
    ++calls; ++waits; assert_owned(p);
    assert(ports[p].installed && (p == 1 || !TEST_AUX_RX));
    last_wait = ticks;
    if (fail_wait) return fail_wait;
    if (ports[p].busy && !ticks) return ESP_ERR_TIMEOUT;
    ports[p].busy = false;
    return ESP_OK;
}

static void init(void)
{
    eg_resource_policy_t policy = {.gpio=eg_board_info()->assignable_gpio_mask};
    policy.controllers[EG_RESOURCE_UART - 1] = eg_board_controller_mask(EG_BOARD_UART);
    eg_resources_init(&resources, &policy);
}
static void test_aux(void)
{
    eg_uart_t uart = {0};
    uint8_t data[8] = {0};
    size_t count = 999;
    const unsigned initial = resources.count;
    assert(eg_uart_open(&uart, &resources, 2, "aux-one", "uart") == ESP_OK);
    assert(resources.count == initial + 2);
    if (TEST_AUX_RX) {
        assert(eg_uart_write(&uart, data, 2, &count) == ESP_ERR_NOT_SUPPORTED && count == 0);
        assert(eg_uart_wait_tx_done(&uart, 1) == ESP_ERR_NOT_SUPPORTED);
        reads = 0; read_first = 1; read_rest = 2;
        assert(eg_uart_read(&uart, data, sizeof(data), &count, 1) == ESP_OK && count == 3);
    } else {
        assert(eg_uart_read(&uart, data, 2, &count, 1) == ESP_ERR_NOT_SUPPORTED && count == 0);
        assert(eg_uart_write(&uart, data, 2, &count) == ESP_OK && count == 1);
        assert(eg_uart_wait_tx_done(&uart, 1) == ESP_OK && last_wait == 1);
    }
    assert(eg_uart_close(&uart) == ESP_OK && resources.count == initial);
    assert(floating[TEST_AUX_RX ? 40 : 39]);
}
static void test_full(void)
{
    eg_uart_t uart = {0}, competing = {0};
    uint8_t data[EG_UART_MAX_TRANSFER] = {0};
    size_t count = 99;
    unsigned before = calls;
    assert(eg_uart_open(&uart, &resources, 1, "missing", "uart") == ESP_ERR_NOT_FOUND);
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "wrong") == ESP_ERR_INVALID_ARG);
    assert(calls == before && resources.count == 0);

    /* Existing foreign SDK owner may not be reconfigured or deleted. */
    ports[1].installed = true;
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_ERR_INVALID_STATE);
    assert(calls == before && resources.count == 0 && ports[1].installed);
    ports[1].installed = false;
    const eg_resource_key_t rx = KEY(EG_RESOURCE_GPIO, 8);
    assert(eg_resources_claim(&resources, 1, &rx, 1));
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_ERR_INVALID_STATE);
    assert(calls == before && resources.count == 1);
    assert(eg_resources_release(&resources, 1, &rx, 1));

    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_OK);
    assert(resources.count == 3);
    test_aux(); /* independent port remains usable with GPS port open */
    assert(resources.count == 3 && ports[1].installed);
    before = calls;
    assert(eg_uart_open(&competing, &resources, 1, "gps-one", "uart") == ESP_ERR_INVALID_STATE);
    assert(calls == before);
    eg_uart_t copy = uart;
    assert(eg_uart_close(&copy) == ESP_ERR_INVALID_STATE);
    assert(eg_uart_write(&copy, data, 1, &count) == ESP_ERR_INVALID_STATE && count == 0);
    assert(eg_uart_read(&uart, data, 0, &count, 1) == ESP_ERR_INVALID_ARG && count == 0);
    assert(eg_uart_read(&uart, data, EG_UART_MAX_TRANSFER + 1, &count, 1) == ESP_ERR_INVALID_ARG);
    assert(eg_uart_read(&uart, data, 1, &count, 1001) == ESP_ERR_INVALID_ARG);
    assert(eg_uart_write(&uart, data, 0, &count) == ESP_ERR_INVALID_ARG);
    assert(eg_uart_write(&uart, data, EG_UART_MAX_TRANSFER + 1, &count) == ESP_ERR_INVALID_ARG);
    assert(eg_uart_wait_tx_done(&uart, 1001) == ESP_ERR_INVALID_ARG);
    assert(calls == before);

    reads = 0; read_first = 0;
    assert(eg_uart_read(&uart, data, sizeof(data), &count, 0) == ESP_ERR_TIMEOUT && count == 0);
    assert(first_wait == 0 && reads == 1);
    reads = 0; read_first = 1; read_rest = 4;
    assert(eg_uart_read(&uart, data, sizeof(data), &count, 1) == ESP_OK && count == 5);
    assert(first_wait == 1 && rest_wait == 0 && data[4] == 0xa5);
    reads = 0; read_rest = -1;
    assert(eg_uart_read(&uart, data, 8, &count, 1000) == ESP_FAIL && count == 1);
    assert(first_wait == 100);
    reads = 0; read_first = -1;
    assert(eg_uart_read(&uart, data, 8, &count, 100) == ESP_FAIL && count == 0);
    write_count = -1;
    assert(eg_uart_write(&uart, data, 8, &count) == ESP_FAIL && count == 0);
    write_count = 0;
    assert(eg_uart_write(&uart, data, 8, &count) == ESP_OK && count == 0);
    write_count = 3;
    assert(eg_uart_write(&uart, data, 8, &count) == ESP_OK && count == 3);
    assert(eg_uart_close(&uart) == ESP_ERR_TIMEOUT && resources.count == 3);
    assert(uart.driver.state == EG_DRIVER_ACTIVE && !floating[7]);
    fail_wait = ESP_ERR_TIMEOUT;
    assert(eg_uart_wait_tx_done(&uart, 1) == ESP_ERR_TIMEOUT && resources.count == 3);
    fail_wait = ESP_OK;
    assert(eg_uart_wait_tx_done(&uart, 1) == ESP_OK && last_wait == 1);
    assert(eg_uart_close(&uart) == ESP_OK && resources.count == 0);
    assert(floating[7] && floating[8]);
    before = calls;
    assert(eg_uart_close(&uart) == ESP_OK && calls == before);
    write_count = 1;
}

static void test_failures(void)
{
    eg_uart_t uart = {0};
    esp_err_t *failures[] = {&fail_install, &fail_config, &fail_mode, &fail_rate, &fail_route};
    for (unsigned n = 0; n < sizeof(failures)/sizeof(failures[0]); ++n) {
        const unsigned reset_before = resets;
        *failures[n] = ESP_FAIL;
        assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_FAIL);
        assert(!ports[1].installed && resources.count == 0 && uart.driver.state == EG_DRIVER_FAILED);
        assert(resets == reset_before + (failures[n] == &fail_route ? 2u : 0u));
        *failures[n] = ESP_OK;
    }
    fail_install = ESP_ERR_NO_MEM; partial_install = true;
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_ERR_NO_MEM);
    assert(!ports[1].installed && !resources.count);
    fail_install = ESP_OK; partial_install = false;
    rate_delta = 3000;
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_ERR_NOT_SUPPORTED);
    assert(!ports[1].installed && !resources.count);
    rate_delta = 0;

    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_OK);
    fail_delete = ESP_FAIL;
    assert(eg_uart_close(&uart) == ESP_FAIL && resources.count == 3);
    assert(uart.driver.state == EG_DRIVER_CLEANUP_FAILED);
    unsigned before = calls;
    fail_delete = ESP_OK;
    assert(eg_uart_close(&uart) == ESP_FAIL && calls == before && resources.count == 3);
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_ERR_INVALID_STATE);
    /* New isolated fixture simulates reboot to exercise a different failure. */
    init(); memset(ports, 0, sizeof(ports)); memset(&uart, 0, sizeof(uart));
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_OK);
    fail_pin = 7;
    assert(eg_uart_close(&uart) == ESP_FAIL && resources.count == 3);
    assert(!ports[1].installed && uart.driver.state == EG_DRIVER_CLEANUP_FAILED);
    before = calls;
    assert(eg_uart_close(&uart) == ESP_FAIL && calls == before);
    fail_pin = -1;
    init(); memset(ports, 0, sizeof(ports)); memset(&uart, 0, sizeof(uart));
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_OK);
    fail_float = 8;
    assert(eg_uart_close(&uart) == ESP_FAIL && resources.count == 3);
    assert(!ports[1].installed && uart.driver.state == EG_DRIVER_CLEANUP_FAILED);
    fail_float = -1;
    init(); memset(ports, 0, sizeof(ports)); memset(&uart, 0, sizeof(uart));
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_OK);
    /* Unexpected loss of native ownership: do not reset or delete pins. */
    ports[1].installed = false;
    before = calls;
    assert(eg_uart_close(&uart) == ESP_ERR_INVALID_STATE && resources.count == 3);
    assert(uart.driver.state == EG_DRIVER_CLEANUP_FAILED && calls == before);
    init(); memset(ports, 0, sizeof(ports)); memset(&uart, 0, sizeof(uart));
    assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") == ESP_OK);
    sticky_delete = true;
    assert(eg_uart_close(&uart) == ESP_ERR_INVALID_STATE && resources.count == 3);
    assert(ports[1].installed && uart.driver.state == EG_DRIVER_CLEANUP_FAILED);
}

int main(void)
{
    init();
    if (!TEST_BOUND || TEST_CONSOLE) {
        eg_uart_t uart = {0};
        assert(eg_uart_open(&uart, &resources, 1, "gps-one", "uart") ==
               (TEST_BOUND ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE));
        assert(calls == 0 && resources.count == 0);
        if (TEST_BOUND) test_aux();
        return 0;
    }
    test_full();
    test_aux();
    test_failures();
    return 0;
}
