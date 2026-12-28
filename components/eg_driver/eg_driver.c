#include "eg_driver.h"
#include <string.h>

/* Controller + up to three common pins. Board validation already checks
 * uniqueness, but recheck eligibility at the boundary before any callback. */
#define KEY_LIMIT 4
typedef struct {
    eg_resource_key_t keys[KEY_LIMIT];
    size_t count;
} key_batch_t;

static bool add(key_batch_t *batch, uint8_t kind, uint8_t index)
{
    if (batch->count == KEY_LIMIT) return false;
    batch->keys[batch->count++] = (eg_resource_key_t){kind, index};
    return true;
}

static bool pin(key_batch_t *batch, uint8_t gpio, bool output, bool optional)
{
    if (optional && gpio == EG_BOARD_NO_PIN) return true;
    if (output ? !eg_board_gpio_output_assignable(gpio) : !eg_board_gpio_assignable(gpio))
        return false;
    return add(batch, EG_RESOURCE_GPIO, gpio);
}

static bool controller(key_batch_t *batch, const eg_board_interface_t *i,
                       eg_resource_kind_t kind)
{
    return i->instance < 16 &&
           (eg_board_controller_mask((eg_board_kind_t)i->kind) & (UINT16_C(1) << i->instance)) &&
           add(batch, kind, i->instance);
}

static bool interface_keys(key_batch_t *batch, const eg_board_interface_t *i)
{
    if (!i) return false;
    switch (i->kind) {
    case EG_BOARD_SPI:
        return controller(batch, i, EG_RESOURCE_SPI) &&
               pin(batch, i->pins.spi.sclk, true, false) &&
               pin(batch, i->pins.spi.mosi, true, true) &&
               pin(batch, i->pins.spi.miso, false, true);
    case EG_BOARD_I2C:
        return controller(batch, i, EG_RESOURCE_I2C) &&
               pin(batch, i->pins.i2c.sda, true, false) &&
               pin(batch, i->pins.i2c.scl, true, false);
    case EG_BOARD_UART:
        return controller(batch, i, EG_RESOURCE_UART) &&
               pin(batch, i->pins.uart.tx, true, true) &&
               pin(batch, i->pins.uart.rx, false, true);
    default: return false;
    }
}

static bool binding_keys(const eg_driver_t *d, key_batch_t *batch)
{
    if (!d->device) return interface_keys(batch, d->interface);
    switch (d->device->kind) {
    case EG_BOARD_GPIO:
        if (!pin(batch,d->device->config.gpio.pin,d->device->config.gpio.output,false))return false;
        if (d->device->peripheral && !strcmp(d->device->driver,"pwm-native")){
            const uint8_t slot=d->device->config.gpio.native_slot;
            return slot>=1 && slot<=3 && add(batch,EG_RESOURCE_PWM,slot);
        }
        return true;
    case EG_BOARD_SPI:
        return pin(batch, d->device->config.spi.cs, true, false);
    case EG_BOARD_I2C:
        return true; /* address belongs to the board's unique per-bus binding */
    case EG_BOARD_UART:
        return interface_keys(batch, d->interface);
    default: return false;
    }
}

/* Revalidate the complete binding rather than trusting an active handle.
 * This detects missing or reassigned claims, including common bus pins.
 * Registry mutation during a live binding remains forbidden. */
static bool owns(const eg_driver_t *d)
{
    key_batch_t batch = {0};
    if (!d || !d->resources || d->owner >= EG_RESOURCE_OWNER_LIMIT ||
        !binding_keys(d, &batch)) return false;
    for (size_t n = 0; n < batch.count; ++n)
        if (eg_resources_owner(d->resources, batch.keys[n]) != d->owner)
            return false;
    return true;
}

static bool startable(const eg_driver_t *d)
{
    return d && (d->state == EG_DRIVER_IDLE || d->state == EG_DRIVER_STOPPED ||
                 d->state == EG_DRIVER_FAILED);
}

static bool common_args(const eg_driver_t *d, const eg_resources_t *r,
                        uint8_t owner, const eg_driver_ops_t *ops)
{
    return startable(d) && r && owner < EG_RESOURCE_OWNER_LIMIT &&
           ops && ops->start && ops->stop &&
           eg_board_info()->schema_version == 2 && eg_board_info()->routing_verified &&
           eg_board_init() == ESP_OK;
}

static uint32_t client_bit(const eg_driver_t *d)
{
    return UINT32_C(1) << d->device_index;
}

static bool attached(const eg_driver_t *d)
{
    return d && d->bus && d->device_index < 32 && d->bus->state == EG_DRIVER_ACTIVE &&
           (d->state == EG_DRIVER_STARTING || d->state == EG_DRIVER_ACTIVE ||
            d->state == EG_DRIVER_STOPPING) &&
           (d->bus->clients & client_bit(d));
}

bool eg_driver_bus_begin(eg_driver_t *d)
{
    if (!attached(d) || d->bus->quarantined || d->bus->transaction ||
        !owns(d) || !owns(d->bus)) return false;
    d->bus->transaction = d->device_index + 1;
    return true;
}

bool eg_driver_bus_end(eg_driver_t *d)
{
    if (!attached(d) || d->bus->transaction != d->device_index + 1) return false;
    d->bus->transaction = 0;
    return true;
}

static bool transaction_open(const eg_driver_t *d)
{
    return d->bus && d->bus->transaction == d->device_index + 1;
}

/* Stage 0 same-owner claims are intentionally idempotent; a driver binding
 * must instead acquire NEW exclusive keys, even for the same manager owner.
 * This prevents one handle from releasing another handle's hardware. */
static bool acquire(eg_driver_t *d, const key_batch_t *batch)
{
    for (size_t n = 0; n < batch->count; ++n)
        if (eg_resources_owner(d->resources, batch->keys[n]) != EG_RESOURCE_NO_OWNER)
            return false;
    return !batch->count || eg_resources_claim(d->resources, d->owner, batch->keys, batch->count);
}

static bool release(eg_driver_t *d, const key_batch_t *batch)
{
    if (transaction_open(d)) return false;
    if (batch->count && !eg_resources_release(d->resources, d->owner, batch->keys, batch->count))
        return false;
    if (d->bus) d->bus->clients &= ~client_bit(d);
    return true;
}

static esp_err_t cleanup(eg_driver_t *d, const key_batch_t *batch, uint8_t final_state)
{
    d->state = EG_DRIVER_STOPPING;
    /* An abandoned callback transaction may still own native storage.
     * Never invoke cleanup while that transaction or stale claims make
     * hardware access unsafe. Retain the remaining claims and quarantine. */
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (!transaction_open(d) && owns(d) && (!d->bus || owns(d->bus)))
        result = d->ops->stop(d->context);
    if (result == ESP_OK && !release(d, batch)) result = ESP_ERR_INVALID_STATE;
    d->cleanup_error = result;
    if (result != ESP_OK && d->bus) d->bus->quarantined = true;
    d->state = result == ESP_OK ? final_state : EG_DRIVER_CLEANUP_FAILED;
    return result;
}

/* Candidate descriptor is only published after successful atomic acquisition.
 * Parent membership is retained until cleanup and exact release succeed. */
static esp_err_t start(eg_driver_t *d, eg_driver_t *candidate)
{
    key_batch_t batch = {0};
    if (!binding_keys(candidate, &batch)) return ESP_ERR_INVALID_ARG;
    if (!acquire(candidate, &batch)) return ESP_ERR_INVALID_STATE;
    *d = *candidate;
    if (d->bus) d->bus->clients |= client_bit(d);
    d->state = EG_DRIVER_STARTING;
    d->error = d->ops->start(d->context);
    if (d->error == ESP_OK && transaction_open(d)) d->error = ESP_ERR_INVALID_STATE;
    if (d->error != ESP_OK) {
        cleanup(d, &batch, EG_DRIVER_FAILED);
        return d->error;
    }
    d->state = EG_DRIVER_ACTIVE;
    return ESP_OK;
}

esp_err_t eg_driver_start_bus(eg_driver_t *d, eg_resources_t *r, uint8_t owner,
                             const char *interface_id, const eg_driver_ops_t *ops, void *context)
{
    if (!common_args(d, r, owner, ops)) return ESP_ERR_INVALID_STATE;
    const eg_board_interface_t *i = eg_board_find_interface(interface_id);
    if (!i) return ESP_ERR_NOT_FOUND;
    if (i->kind != EG_BOARD_SPI && i->kind != EG_BOARD_I2C) return ESP_ERR_INVALID_ARG;
    eg_driver_t candidate = {.ops=ops, .context=context, .resources=r, .interface=i, .owner=owner};
    return start(d, &candidate);
}

esp_err_t eg_driver_start_device(eg_driver_t *d, eg_resources_t *r, uint8_t owner,
                                const char *device_id, const char *driver_id, eg_driver_t *bus,
                                const eg_driver_ops_t *ops, void *context)
{
    if (!common_args(d, r, owner, ops)) return ESP_ERR_INVALID_STATE;
    const eg_board_device_t *device = eg_board_find_device(device_id);
    if (!device) return ESP_ERR_NOT_FOUND;
    if (!driver_id || strcmp(device->driver, driver_id) != 0) return ESP_ERR_INVALID_ARG;
    size_t count;
    const eg_board_device_t *devices = eg_board_devices(&count);
    if (!devices || count > 32) return ESP_ERR_INVALID_STATE;
    const size_t index = (size_t)(device - devices);
    if (index >= count) return ESP_ERR_INVALID_STATE;
    const bool shared = device->kind == EG_BOARD_SPI || device->kind == EG_BOARD_I2C;
    const eg_board_interface_t *i = NULL;
    if (device->kind != EG_BOARD_GPIO) {
        const eg_board_interface_t *interfaces = eg_board_interfaces(&count);
        if (!interfaces || device->interface_index >= count) return ESP_ERR_INVALID_ARG;
        i = &interfaces[device->interface_index];
        if (i->kind != device->kind) return ESP_ERR_INVALID_ARG;
    } else if (device->interface_index != EG_BOARD_NO_INTERFACE) return ESP_ERR_INVALID_ARG;
    if (shared) {
        if (!bus || bus == d || bus->state != EG_DRIVER_ACTIVE || bus->device ||
            bus->resources != r || bus->interface != i || bus->quarantined || bus->transaction ||
            !owns(bus) ||
            (bus->clients & (UINT32_C(1) << index))) return ESP_ERR_INVALID_STATE;
    } else if (bus) return ESP_ERR_INVALID_ARG;
    eg_driver_t candidate = {.ops=ops, .context=context, .resources=r, .interface=i,
        .device=device, .bus=bus, .owner=owner, .device_index=(uint8_t)index};
    return start(d, &candidate);
}

esp_err_t eg_driver_stop(eg_driver_t *d)
{
    if (!d) return ESP_ERR_INVALID_ARG;
    if (d->state == EG_DRIVER_IDLE || d->state == EG_DRIVER_STOPPED ||
        d->state == EG_DRIVER_FAILED) return ESP_OK;
    if (d->state == EG_DRIVER_CLEANUP_FAILED) return d->cleanup_error;
    if (d->state != EG_DRIVER_ACTIVE || d->clients || d->transaction ||
        (d->bus && d->bus->transaction)) return ESP_ERR_INVALID_STATE;
    key_batch_t batch = {0};
    if (!binding_keys(d, &batch)) return ESP_ERR_INVALID_STATE;
    d->error = cleanup(d, &batch, EG_DRIVER_STOPPED);
    return d->error;
}
