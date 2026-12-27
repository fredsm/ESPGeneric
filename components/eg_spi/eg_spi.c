#include "eg_spi.h"
#include "soc/soc_caps.h"
#include "esp_memory_utils.h"

_Static_assert(EG_SPI_MAX_TRANSFER <= SOC_SPI_MAXIMUM_BUFFER_SIZE, "non-DMA SPI limit");
#include <string.h>

static const eg_driver_ops_t bus_ops, device_ops;

static bool verified(void)
{
    const eg_board_info_t *board = eg_board_info();
    return board->schema_version == 2 && board->routing_verified;
}

static bool bus_valid(const eg_board_interface_t *i)
{
    return i && i->kind == EG_BOARD_SPI && (i->instance == SPI2_HOST || i->instance == SPI3_HOST) &&
           (eg_board_controller_mask(EG_BOARD_SPI) & (UINT16_C(1) << i->instance)) &&
           i->rate > 0 && i->rate <= 40000000 &&
           eg_board_gpio_output_assignable(i->pins.spi.sclk) &&
           (i->pins.spi.mosi != EG_BOARD_NO_PIN || i->pins.spi.miso != EG_BOARD_NO_PIN) &&
           (i->pins.spi.mosi == EG_BOARD_NO_PIN || eg_board_gpio_output_assignable(i->pins.spi.mosi)) &&
           (i->pins.spi.miso == EG_BOARD_NO_PIN || eg_board_gpio_assignable(i->pins.spi.miso));
}

static bool owns(const eg_driver_t *d, uint8_t kind, uint8_t index)
{
    const eg_resource_key_t key = {kind, index};
    return d->resources && d->owner < EG_RESOURCE_OWNER_LIMIT &&
           eg_resources_owner(d->resources, key) == d->owner;
}

static bool bus_owned(const eg_spi_bus_t *bus)
{
    if (!bus || bus->driver.ops != &bus_ops || bus->driver.context != bus ||
        !verified() || !bus_valid(bus->driver.interface)) return false;
    const eg_driver_t *d = &bus->driver;
    const eg_board_interface_t *i = d->interface;
    return owns(d, EG_RESOURCE_SPI, i->instance) &&
           owns(d, EG_RESOURCE_GPIO, i->pins.spi.sclk) &&
           (i->pins.spi.mosi == EG_BOARD_NO_PIN || owns(d, EG_RESOURCE_GPIO, i->pins.spi.mosi)) &&
           (i->pins.spi.miso == EG_BOARD_NO_PIN || owns(d, EG_RESOURCE_GPIO, i->pins.spi.miso));
}

static bool bus_active(const eg_spi_bus_t *bus)
{
    return bus_owned(bus) && bus->driver.state == EG_DRIVER_ACTIVE && bus->installed;
}

static int native_pin(uint8_t pin)
{
    return pin == EG_BOARD_NO_PIN ? -1 : pin;
}

static esp_err_t start_bus(void *context)
{
    eg_spi_bus_t *bus = context;
    if (!bus_owned(bus) || bus->installed || bus->pending) return ESP_ERR_INVALID_STATE;
    const eg_board_interface_t *i = bus->driver.interface;
    const spi_bus_config_t config = {
        .mosi_io_num = native_pin(i->pins.spi.mosi),
        .miso_io_num = native_pin(i->pins.spi.miso),
        .sclk_io_num = i->pins.spi.sclk,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .data4_io_num = -1, .data5_io_num = -1, .data6_io_num = -1, .data7_io_num = -1,
        .max_transfer_sz = EG_SPI_MAX_TRANSFER,
        .flags = 0, .intr_flags = 0,
    };
    const esp_err_t err = spi_bus_initialize((spi_host_device_t)i->instance, &config, SPI_DMA_DISABLED);
    if (err == ESP_OK) bus->installed = true;
    return err;
}

static esp_err_t stop_bus(void *context)
{
    eg_spi_bus_t *bus = context;
    if (!bus_owned(bus) || bus->pending) return ESP_ERR_INVALID_STATE;
    if (!bus->installed) return ESP_OK; /* SDK rejected init, no wrapper-owned bus */
    const esp_err_t err = spi_bus_free((spi_host_device_t)bus->driver.interface->instance);
    if (err == ESP_OK) bus->installed = false;
    return err;
}

static const eg_driver_ops_t bus_ops = {.start=start_bus, .stop=stop_bus};

esp_err_t eg_spi_bus_open(eg_spi_bus_t *bus, eg_resources_t *r, uint8_t owner, const char *id)
{
    if (!bus || !r || !id || !id[0]) return ESP_ERR_INVALID_ARG;
    if (!verified() || bus->installed || bus->pending) return ESP_ERR_INVALID_STATE;
    if (!esp_ptr_internal(bus) || !esp_ptr_internal((const uint8_t *)bus + sizeof(*bus) - 1))
        return ESP_ERR_INVALID_ARG;
    const eg_board_interface_t *i = eg_board_find_interface(id);
    if (!i) return ESP_ERR_NOT_FOUND;
    if (!bus_valid(i)) return ESP_ERR_INVALID_ARG;
    return eg_driver_start_bus(&bus->driver, r, owner, id, &bus_ops, bus);
}

esp_err_t eg_spi_bus_close(eg_spi_bus_t *bus)
{
    if (!bus) return ESP_ERR_INVALID_ARG;
    if (bus->driver.state != EG_DRIVER_IDLE &&
        (bus->driver.ops != &bus_ops || bus->driver.context != bus)) return ESP_ERR_INVALID_STATE;
    if (bus->pending) return ESP_ERR_INVALID_STATE;
    return eg_driver_stop(&bus->driver);
}

static bool device_valid(const eg_board_device_t *d, const eg_board_interface_t *i)
{
    return d && i && d->kind == EG_BOARD_SPI && d->config.spi.mode <= 3 &&
           d->config.spi.cs_active_high <= 1 && d->config.spi.clock_hz > 0 &&
           d->config.spi.clock_hz <= i->rate && eg_board_gpio_output_assignable(d->config.spi.cs);
}

static eg_spi_bus_t *parent(const eg_spi_device_t *device)
{
    if (!device || device->driver.ops != &device_ops || device->driver.context != device ||
        !device->driver.bus || device->driver.bus->ops != &bus_ops) return NULL;
    eg_spi_bus_t *bus = device->driver.bus->context;
    const eg_driver_t *d = &device->driver;
    if (!bus_active(bus) || &bus->driver != d->bus || d->resources != bus->driver.resources ||
        d->interface != bus->driver.interface || !device_valid(d->device, d->interface) ||
        d->device_index >= 32 || !(bus->driver.clients & (UINT32_C(1) << d->device_index)) ||
        !owns(d, EG_RESOURCE_GPIO, d->device->config.spi.cs)) return NULL;
    return bus;
}

static esp_err_t start_device(void *context)
{
    eg_spi_device_t *dev = context;
    eg_spi_bus_t *bus = parent(dev);
    if (!bus || bus->driver.quarantined || bus->pending || dev->native ||
        dev->registration_attempted) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *d = dev->driver.device;
    const spi_device_interface_config_t config = {
        .mode = d->config.spi.mode,
        .clock_speed_hz = (int)d->config.spi.clock_hz,
        .spics_io_num = d->config.spi.cs,
        .flags = d->config.spi.cs_active_high ? SPI_DEVICE_POSITIVE_CS : 0,
        .queue_size = 1,
    };
    dev->registration_attempted = true;
    const esp_err_t err = spi_bus_add_device((spi_host_device_t)bus->driver.interface->instance,
                                             &config, &dev->native);
    if (err != ESP_OK) return err;
    if (!dev->native) return ESP_ERR_INVALID_STATE;
    /* SDK clock divider may round the requested rate. Reject a reported
     * overshoot; its kHz granularity is not physical frequency verification. */
    int khz = 0;
    const esp_err_t freq_error = spi_device_get_actual_freq(dev->native, &khz);
    if (freq_error != ESP_OK) return freq_error;
    return khz > 0 && (uint32_t)khz <= d->config.spi.clock_hz / 1000
        ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
}

static esp_err_t stop_device(void *context)
{
    eg_spi_device_t *dev = context;
    eg_spi_bus_t *bus = parent(dev);
    if (!bus || bus->pending) return ESP_ERR_INVALID_STATE;
    /* Pinned SDK can fail after internal CS-slot registration, before it
     * publishes a device handle. Do not release an uncertain CS binding. */
    if (!dev->native) return dev->registration_attempted ? ESP_ERR_INVALID_STATE : ESP_OK;
    const esp_err_t err = spi_bus_remove_device(dev->native);
    if (err == ESP_OK) {
        dev->native = NULL;
        dev->registration_attempted = false;
    }
    return err;
}

static const eg_driver_ops_t device_ops = {.start=start_device, .stop=stop_device};

static unsigned clients(uint32_t bits)
{
    unsigned n = 0;
    while (bits) { bits &= bits - 1; ++n; }
    return n;
}

esp_err_t eg_spi_device_open(eg_spi_device_t *dev, eg_spi_bus_t *bus,
                             uint8_t owner, const char *id, const char *driver_id)
{
    if (!dev || !bus || !id || !id[0] || !driver_id || !driver_id[0]) return ESP_ERR_INVALID_ARG;
    if (!bus_active(bus) || bus->pending || bus->driver.quarantined || dev->native ||
        dev->registration_attempted) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *d = eg_board_find_device(id);
    if (!d) return ESP_ERR_NOT_FOUND;
    if (!device_valid(d, bus->driver.interface)) return ESP_ERR_INVALID_ARG;
    /* Native CS count depends on the particular controller (6 / 3). */
    if (clients(bus->driver.clients) >= (unsigned)SOC_SPI_PERIPH_CS_NUM(bus->driver.interface->instance))
        return ESP_ERR_NOT_FOUND;
    return eg_driver_start_device(&dev->driver, bus->driver.resources, owner, id, driver_id,
                                  &bus->driver, &device_ops, dev);
}

esp_err_t eg_spi_device_close(eg_spi_device_t *dev)
{
    if (!dev) return ESP_ERR_INVALID_ARG;
    if (dev->driver.state != EG_DRIVER_IDLE &&
        (dev->driver.ops != &device_ops || dev->driver.context != dev)) return ESP_ERR_INVALID_STATE;
    return eg_driver_stop(&dev->driver);
}

static bool valid_wait(unsigned ms)
{
    return ms && ms <= EG_SPI_MAX_TIMEOUT_MS;
}

static TickType_t wait_ticks(unsigned ms)
{
    TickType_t ticks = pdMS_TO_TICKS(ms);
    return ticks ? ticks : 1;
}

/* Completion is reaped before releasing the guard, even after timeout.
 * Non-timeout failures leave the bus permanently quarantined: SDK ownership
 * of the persistent descriptor cannot be proven to have ended. */
static esp_err_t finish(eg_spi_device_t *dev, eg_spi_bus_t *bus, uint8_t *rx,
                        size_t bytes, unsigned ms)
{
    spi_transaction_t *completed = NULL;
    const esp_err_t err = spi_device_get_trans_result(dev->native, &completed, wait_ticks(ms));
    if (err == ESP_ERR_TIMEOUT) return err;
    if (err != ESP_OK || completed != &bus->descriptor) {
        bus->driver.quarantined = true;
        return err != ESP_OK ? err : ESP_ERR_INVALID_STATE;
    }
    if (!eg_driver_bus_end(&dev->driver)) {
        bus->driver.quarantined = true;
        return ESP_ERR_INVALID_STATE;
    }
    bus->pending = false;
    if (rx) memcpy(rx, bus->rx_words, bytes);
    return ESP_OK;
}

esp_err_t eg_spi_transfer(eg_spi_device_t *dev, const uint8_t *tx, uint8_t *rx,
                          size_t bytes, unsigned ms)
{
    if ((!tx && !rx) || !bytes || bytes > EG_SPI_MAX_TRANSFER || !valid_wait(ms))
        return ESP_ERR_INVALID_ARG;
    eg_spi_bus_t *bus = parent(dev);
    if (!bus || dev->driver.state != EG_DRIVER_ACTIVE || !dev->native || bus->pending ||
        bus->driver.quarantined) return ESP_ERR_INVALID_STATE;
    const eg_board_interface_t *i = bus->driver.interface;
    if ((tx && i->pins.spi.mosi == EG_BOARD_NO_PIN) || (rx && i->pins.spi.miso == EG_BOARD_NO_PIN))
        return ESP_ERR_INVALID_ARG;
    if (!eg_driver_bus_begin(&dev->driver)) return ESP_ERR_INVALID_STATE;

    /* Native ISR may retain this storage on timeout. Never give it a caller
     * buffer or a stack descriptor. Copy only the bounded active bytes. */
    if (tx) memcpy(bus->tx_words, tx, bytes);
    else if (i->pins.spi.mosi != EG_BOARD_NO_PIN) memset(bus->tx_words, 0, bytes);
    bus->descriptor = (spi_transaction_t){
        .length = bytes * 8,
        .rxlength = rx ? bytes * 8 : 0,
        .tx_buffer = i->pins.spi.mosi == EG_BOARD_NO_PIN ? NULL : bus->tx_words,
        .rx_buffer = rx ? bus->rx_words : NULL,
    };
    /* One queue slot, no waiting for submission under the single-owner
     * guard. Pinned SDK errors here precede acceptance of the descriptor. */
    const esp_err_t err = spi_device_queue_trans(dev->native, &bus->descriptor, 0);
    if (err != ESP_OK) {
        if (!eg_driver_bus_end(&dev->driver)) bus->driver.quarantined = true;
        return err;
    }
    bus->pending = true;
    return finish(dev, bus, rx, bytes, ms);
}

esp_err_t eg_spi_drain(eg_spi_device_t *dev, unsigned ms)
{
    if (!valid_wait(ms)) return ESP_ERR_INVALID_ARG;
    eg_spi_bus_t *bus = parent(dev);
    if (!bus || dev->driver.state != EG_DRIVER_ACTIVE || !dev->native || !bus->pending ||
        bus->driver.quarantined || bus->driver.transaction != dev->driver.device_index + 1)
        return ESP_ERR_INVALID_STATE;
    return finish(dev, bus, NULL, 0, ms);
}
