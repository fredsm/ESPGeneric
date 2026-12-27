#include "eg_i2c.h"
#include "driver/i2c_master.h"

static const eg_driver_ops_t bus_ops, device_ops;

static bool verified(void)
{
    const eg_board_info_t *board = eg_board_info();
    return board->schema_version == 2 && board->routing_verified;
}

static bool bus_valid(const eg_board_interface_t *i)
{
    return i && i->kind == EG_BOARD_I2C && i->instance < 2 &&
           (eg_board_controller_mask(EG_BOARD_I2C) & (UINT16_C(1) << i->instance)) &&
           i->rate > 0 && i->rate <= 400000 &&
           i->pins.i2c.sda != i->pins.i2c.scl &&
           eg_board_gpio_output_assignable(i->pins.i2c.sda) &&
           eg_board_gpio_output_assignable(i->pins.i2c.scl);
}

static bool owns(const eg_driver_t *d, uint8_t kind, uint8_t index)
{
    const eg_resource_key_t key = {kind, index};
    return d->resources && d->owner < EG_RESOURCE_OWNER_LIMIT &&
           eg_resources_owner(d->resources, key) == d->owner;
}

static bool bus_owned(const eg_i2c_bus_t *bus)
{
    if (!bus || bus->driver.ops != &bus_ops || bus->driver.context != bus ||
        !verified() || !bus_valid(bus->driver.interface)) return false;
    const eg_driver_t *d = &bus->driver;
    const eg_board_interface_t *i = d->interface;
    return owns(d, EG_RESOURCE_I2C, i->instance) &&
           owns(d, EG_RESOURCE_GPIO, i->pins.i2c.sda) &&
           owns(d, EG_RESOURCE_GPIO, i->pins.i2c.scl);
}

static bool bus_active(const eg_i2c_bus_t *bus)
{
    return bus_owned(bus) && bus->driver.state == EG_DRIVER_ACTIVE && bus->native;
}

static esp_err_t start_bus(void *context)
{
    eg_i2c_bus_t *bus = context;
    if (!bus_owned(bus) || bus->native) return ESP_ERR_INVALID_STATE;
    const eg_board_interface_t *i = bus->driver.interface;
    const i2c_master_bus_config_t config = {
        .i2c_port = i->instance,
        .sda_io_num = i->pins.i2c.sda,
        .scl_io_num = i->pins.i2c.scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = {.enable_internal_pullup = false, .allow_pd = false},
    };
    i2c_master_bus_handle_t handle = NULL;
    const esp_err_t err = i2c_new_master_bus(&config, &handle);
    bus->native = handle;
    return err;
}

static esp_err_t stop_bus(void *context)
{
    eg_i2c_bus_t *bus = context;
    if (!bus_owned(bus)) return ESP_ERR_INVALID_STATE;
    if (!bus->native) return ESP_OK; /* SDK failed before publishing handle */
    const esp_err_t err = i2c_del_master_bus(bus->native);
    if (err == ESP_OK) bus->native = NULL;
    return err;
}

static const eg_driver_ops_t bus_ops = {.start=start_bus, .stop=stop_bus};

esp_err_t eg_i2c_bus_open(eg_i2c_bus_t *bus, eg_resources_t *resources,
                          uint8_t owner, const char *interface_id)
{
    if (!bus || !resources || !interface_id || !interface_id[0]) return ESP_ERR_INVALID_ARG;
    if (!verified() || bus->native) return ESP_ERR_INVALID_STATE;
    const eg_board_interface_t *i = eg_board_find_interface(interface_id);
    if (!i) return ESP_ERR_NOT_FOUND;
    if (!bus_valid(i)) return ESP_ERR_INVALID_ARG;
    return eg_driver_start_bus(&bus->driver, resources, owner, interface_id, &bus_ops, bus);
}

esp_err_t eg_i2c_bus_close(eg_i2c_bus_t *bus)
{
    if (!bus) return ESP_ERR_INVALID_ARG;
    if (bus->driver.state != EG_DRIVER_IDLE &&
        (bus->driver.ops != &bus_ops || bus->driver.context != bus)) return ESP_ERR_INVALID_STATE;
    return eg_driver_stop(&bus->driver);
}

static bool device_valid(const eg_board_device_t *d)
{
    return d && d->kind == EG_BOARD_I2C && d->config.i2c.address >= 0x08 &&
           d->config.i2c.address <= 0x77;
}

static eg_i2c_bus_t *parent(const eg_i2c_device_t *device)
{
    if (!device || device->driver.ops != &device_ops || device->driver.context != device ||
        !device_valid(device->driver.device) || !device->driver.bus ||
        device->driver.bus->ops != &bus_ops) return NULL;
    eg_i2c_bus_t *bus = device->driver.bus->context;
    if (!bus_active(bus) || &bus->driver != device->driver.bus ||
        device->driver.resources != bus->driver.resources ||
        device->driver.interface != bus->driver.interface ||
        device->driver.device_index >= 32 ||
        !(bus->driver.clients & (UINT32_C(1) << device->driver.device_index))) return NULL;
    return bus;
}

static esp_err_t start_device(void *context)
{
    eg_i2c_device_t *device = context;
    eg_i2c_bus_t *bus = parent(device);
    if (!bus || bus->driver.quarantined || device->native) return ESP_ERR_INVALID_STATE;
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = device->driver.device->config.i2c.address,
        .scl_speed_hz = bus->driver.interface->rate,
        .scl_wait_us = 0, /* native default clock-stretch policy */
        .flags = {.disable_ack_check = false},
    };
    i2c_master_dev_handle_t handle = NULL;
    const esp_err_t err = i2c_master_bus_add_device(bus->native, &config, &handle);
    device->native = handle;
    return err;
}

static esp_err_t stop_device(void *context)
{
    eg_i2c_device_t *device = context;
    /* Removing a native handle is not a data transaction. Other clients can
     * still close on a quarantined bus, if ownership and the SDK allow it. */
    if (!parent(device)) return ESP_ERR_INVALID_STATE;
    if (!device->native) return ESP_OK;
    const esp_err_t err = i2c_master_bus_rm_device(device->native);
    if (err == ESP_OK) device->native = NULL;
    return err;
}

static const eg_driver_ops_t device_ops = {.start=start_device, .stop=stop_device};

esp_err_t eg_i2c_device_open(eg_i2c_device_t *device, eg_i2c_bus_t *bus,
                             uint8_t owner, const char *device_id, const char *driver_id)
{
    if (!device || !bus || !device_id || !device_id[0] || !driver_id || !driver_id[0])
        return ESP_ERR_INVALID_ARG;
    if (!bus_active(bus) || device->native) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *binding = eg_board_find_device(device_id);
    if (!binding) return ESP_ERR_NOT_FOUND;
    if (!device_valid(binding)) return ESP_ERR_INVALID_ARG;
    return eg_driver_start_device(&device->driver, bus->driver.resources, owner,
                                  device_id, driver_id, &bus->driver, &device_ops, device);
}

esp_err_t eg_i2c_device_close(eg_i2c_device_t *device)
{
    if (!device) return ESP_ERR_INVALID_ARG;
    if (device->driver.state != EG_DRIVER_IDLE &&
        (device->driver.ops != &device_ops || device->driver.context != device))
        return ESP_ERR_INVALID_STATE;
    return eg_driver_stop(&device->driver);
}

static esp_err_t transfer(eg_i2c_device_t *device, const uint8_t *w, size_t wn,
                          uint8_t *r, size_t rn, unsigned timeout_ms)
{
    if ((!wn && !rn) || (wn && !w) || (rn && !r) || wn > EG_I2C_MAX_TRANSFER ||
        rn > EG_I2C_MAX_TRANSFER - wn || !timeout_ms || timeout_ms > EG_I2C_MAX_TIMEOUT_MS)
        return ESP_ERR_INVALID_ARG;
    if (!parent(device) || device->driver.state != EG_DRIVER_ACTIVE || !device->native ||
        !eg_driver_bus_begin(&device->driver)) return ESP_ERR_INVALID_STATE;

    const int wait = (int)timeout_ms;
    const esp_err_t err = wn && rn ? i2c_master_transmit_receive(device->native, w, wn, r, rn, wait)
                         : wn ? i2c_master_transmit(device->native, w, wn, wait)
                              : i2c_master_receive(device->native, r, rn, wait);
    if (!eg_driver_bus_end(&device->driver)) {
        device->driver.bus->quarantined = true;
        return ESP_ERR_INVALID_STATE;
    }
    return err;
}

esp_err_t eg_i2c_write(eg_i2c_device_t *d, const uint8_t *data, size_t n, unsigned ms)
{
    return transfer(d, data, n, NULL, 0, ms);
}

esp_err_t eg_i2c_read(eg_i2c_device_t *d, uint8_t *data, size_t n, unsigned ms)
{
    return transfer(d, NULL, 0, data, n, ms);
}

esp_err_t eg_i2c_write_read(eg_i2c_device_t *d, const uint8_t *w, size_t wn,
                            uint8_t *r, size_t rn, unsigned ms)
{
    if (!wn || !rn) return ESP_ERR_INVALID_ARG;
    return transfer(d, w, wn, r, rn, ms);
}
