#include "eg_storage_sdspi.h"
#include "eg_storage_sd_media.h"
#include "eg_board.h"
#include "driver/spi_master.h"
#include "driver/sdspi_host.h"
#include "driver/gpio.h"
#include "sdmmc_cmd.h"
#include "diskio_impl.h"
#include <stdlib.h>
#include <string.h>

/* Dedicated host only: no generic SPI bus, no SDIO interrupt or CD/WP GPIO,
 * no VFS, no automatic mount/format, no task or application block cache. */
#define CLAIM_COUNT 5
#define DMA_TRANSFER_MAX 1024
typedef struct {
    eg_sd_media_t media; /* shared diskio and filesystem state */
    eg_resources_t *resources;
    const eg_board_interface_t *interface;
    const eg_board_device_t *device;
    sdspi_dev_handle_t handle;
    uint8_t owner;
    bool claimed, bus, attempted, attached;
} sd_context_t;

static sd_context_t sd = {.media=EG_SD_MEDIA_INIT};

static bool binding_valid(const eg_board_interface_t *i, const eg_board_device_t *d)
{
    return i && d && i->kind == EG_BOARD_SPI && d->kind == EG_BOARD_SPI &&
        (i->instance == SPI2_HOST || i->instance == SPI3_HOST) &&
        (eg_board_controller_mask(EG_BOARD_SPI) & (UINT16_C(1) << i->instance)) &&
        d->config.spi.mode == 0 && !d->config.spi.cs_active_high &&
        d->config.spi.clock_hz >= 400000 && d->config.spi.clock_hz <= 20000000 &&
        d->config.spi.clock_hz <= i->rate &&
        eg_board_gpio_output_assignable(i->pins.spi.sclk) &&
        eg_board_gpio_output_assignable(i->pins.spi.mosi) &&
        eg_board_gpio_assignable(i->pins.spi.miso) &&
        eg_board_gpio_output_assignable(d->config.spi.cs) &&
        i->pins.spi.sclk != i->pins.spi.mosi && i->pins.spi.sclk != i->pins.spi.miso &&
        i->pins.spi.mosi != i->pins.spi.miso && d->config.spi.cs != i->pins.spi.sclk &&
        d->config.spi.cs != i->pins.spi.mosi && d->config.spi.cs != i->pins.spi.miso;
}

static void keys(const sd_context_t *c, eg_resource_key_t out[CLAIM_COUNT])
{
    const eg_board_interface_t *i = c->interface;
    out[0] = (eg_resource_key_t){EG_RESOURCE_SPI, i->instance};
    out[1] = (eg_resource_key_t){EG_RESOURCE_GPIO, i->pins.spi.sclk};
    out[2] = (eg_resource_key_t){EG_RESOURCE_GPIO, i->pins.spi.mosi};
    out[3] = (eg_resource_key_t){EG_RESOURCE_GPIO, i->pins.spi.miso};
    out[4] = (eg_resource_key_t){EG_RESOURCE_GPIO, c->device->config.spi.cs};
}

static bool owns(const sd_context_t *c)
{
    eg_resource_key_t batch[CLAIM_COUNT];
    if (!c->claimed) return false;
    keys(c, batch);
    for (unsigned n = 0; n < CLAIM_COUNT; ++n)
        if (eg_resources_owner(c->resources, batch[n]) != c->owner) return false;
    return true;
}

static esp_err_t claim(sd_context_t *c)
{
    if (!binding_valid(c->interface, c->device) || c->claimed) return ESP_ERR_INVALID_STATE;
    eg_resource_key_t batch[CLAIM_COUNT];
    keys(c, batch);
    /* Same-owner registry claims are idempotent, but this provider must
     * acquire NEW keys including against an existing SPI binding. */
    for (unsigned n = 0; n < CLAIM_COUNT; ++n)
        if (eg_resources_owner(c->resources, batch[n]) != EG_RESOURCE_NO_OWNER)
            return ESP_ERR_INVALID_STATE;
    if (!eg_resources_claim(c->resources, c->owner, batch, CLAIM_COUNT))
        return ESP_ERR_INVALID_STATE;
    c->claimed = true;
    return ESP_OK;
}

static bool media_owns(const eg_sd_media_t *media)
{
    return owns((const sd_context_t *)media);
}

/* Use conservative divisors of the SPI reference clock, never round the
 * board ceiling upwards. The SDK reports its actual clock after card init. */
static int max_khz(uint32_t hz)
{
    static const uint16_t rates[] = {20000, 10000, 5000, 4000, 2000, 1000, 500, 400};
    for (unsigned n = 0; n < sizeof(rates)/sizeof(rates[0]); ++n)
        if (hz / 1000 >= rates[n]) return rates[n];
    return 400;
}

static esp_err_t sd_mount(void *ctx, bool writable)
{
    sd_context_t *c = ctx;
    if (c->bus || c->attempted || c->media.card || c->media.registered || c->media.fat.fs)
        return ESP_ERR_INVALID_STATE;
    esp_err_t err = ff_diskio_get_drive(&c->media.fat.drive);
    if (err) return err;
    err = claim(c);
    if (err) return err;
    const eg_board_interface_t *i = c->interface;
    const spi_bus_config_t bus_config = {
        .mosi_io_num=i->pins.spi.mosi, .miso_io_num=i->pins.spi.miso,
        .sclk_io_num=i->pins.spi.sclk, .quadwp_io_num=-1, .quadhd_io_num=-1,
        .data4_io_num=-1, .data5_io_num=-1, .data6_io_num=-1, .data7_io_num=-1,
        .max_transfer_sz=DMA_TRANSFER_MAX
    };
    err = spi_bus_initialize((spi_host_device_t)i->instance, &bus_config, SPI_DMA_CH_AUTO);
    if (err) return err; /* do not free a foreign or already occupied native bus */
    c->bus = true;
    err = sdspi_host_init(); /* v5.5.2 no-op; never use global deinit */
    if (err) return err;
    sdspi_device_config_t config = SDSPI_DEVICE_CONFIG_DEFAULT();
    config.host_id = (spi_host_device_t)i->instance;
    config.gpio_cs = c->device->config.spi.cs;
    config.gpio_cd = SDSPI_SLOT_NO_CD;
    config.gpio_wp = SDSPI_SLOT_NO_WP;
    config.gpio_int = SDSPI_SLOT_NO_INT;
    c->attempted = true;
    err = sdspi_host_init_device(&config, &c->handle);
    if (err) return err;
    c->attached = true; /* handle zero is valid */
    c->media.card = calloc(1, sizeof(*c->media.card));
    if (!c->media.card) return ESP_ERR_NO_MEM;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = c->handle;
    host.max_freq_khz = max_khz(c->device->config.spi.clock_hz);
    err = sdmmc_card_init(&host, c->media.card);
    if (err) return err;
    int actual = 0;
    err = sdspi_host_get_real_freq(c->handle, &actual);
    if (err) return err;
    if (actual <= 0 || (uint32_t)actual > c->device->config.spi.clock_hz / 1000 ||
        !eg_sd_media_supported(&c->media)) return ESP_ERR_NOT_SUPPORTED;
    return eg_sd_media_mount(&c->media, writable, media_owns);
}

static esp_err_t sd_unmount(void *ctx)
{
    sd_context_t *c = ctx;
    if (c->claimed && !owns(c)) return ESP_ERR_INVALID_STATE;
    esp_err_t err = eg_sd_media_detach(&c->media);
    if (err) return err;
    free(c->media.card);
    c->media.card = NULL;
    if (c->attached) {
        err = sdspi_host_remove_device(c->handle);
        if (err) return err;
        c->attached = false;
    }
    if (c->bus) {
        /* SDK remove can mask a native device teardown error. Bus free
         * must succeed before releasing any controller or pin claims. */
        err = spi_bus_free((spi_host_device_t)c->interface->instance);
        if (err) return err;
        c->bus = false;
        /* SDK bus free ignores gpio_reset_pin results. Verify each owned
         * signal before releasing the registry claims. */
        err = gpio_reset_pin((gpio_num_t)c->interface->pins.spi.sclk);
        if (err) return err;
        err = gpio_reset_pin((gpio_num_t)c->interface->pins.spi.mosi);
        if (err) return err;
        err = gpio_reset_pin((gpio_num_t)c->interface->pins.spi.miso);
        if (err) return err;
    }
    if (c->attempted) {
        err = gpio_reset_pin((gpio_num_t)c->device->config.spi.cs);
        if (err) return err;
        c->attempted = false;
    }
    if (c->claimed) {
        eg_resource_key_t batch[CLAIM_COUNT];
        keys(c, batch);
        if (!eg_resources_release(c->resources, c->owner, batch, CLAIM_COUNT))
            return ESP_ERR_INVALID_STATE;
        c->claimed = false;
    }
    return ESP_OK;
}

static const eg_storage_ops_t lifecycle = {.mount=sd_mount, .unmount=sd_unmount};
static const eg_storage_provider_t provider = {
    .ops=&lifecycle, .context=&sd, .id=EG_STORAGE_SDSPI_VOLUME, .kind=EG_STORAGE_SDSPI,
    .capabilities=EG_STORAGE_READ | EG_STORAGE_WRITE | EG_STORAGE_REMOVABLE,
    .filesystem=&eg_fat_fs_ops /* never format removable media in this phase */
};

const eg_storage_provider_t *eg_storage_sdspi_provider(eg_resources_t *resources, uint8_t owner)
{
    if (!resources || owner >= EG_RESOURCE_OWNER_LIMIT || sd.resources ||
        eg_board_info()->schema_version != 2 || !eg_board_info()->routing_verified ||
        eg_board_init() != ESP_OK) return NULL;
    size_t count = 0, interface_count = 0;
    const eg_board_device_t *devices = eg_board_devices(&count);
    const eg_board_interface_t *interfaces = eg_board_interfaces(&interface_count);
    const eg_board_device_t *device = NULL;
    for (size_t n = 0; n < count; ++n) {
        if (strcmp(devices[n].driver, "storage-sdspi") != 0) continue;
        if (device) return NULL;
        device = &devices[n];
    }
    if (!device || device->interface_index >= interface_count || !interfaces) return NULL;
    const eg_board_interface_t *i = &interfaces[device->interface_index];
    if (!binding_valid(i, device)) return NULL;
    for (size_t n = 0; n < count; ++n)
        if (&devices[n] != device && devices[n].interface_index == device->interface_index)
            return NULL;
    sd.resources = resources;
    sd.owner = owner;
    sd.device = device;
    sd.interface = i;
    return &provider;
}
