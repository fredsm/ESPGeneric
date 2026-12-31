#include "eg_storage_sdmmc.h"
#ifdef EG_SDMMC_SHARED
#include "eg_sdmmc_shared.h"
#endif
#include "eg_storage_sd_media.h"
#include "eg_board.h"
#include "driver/sdmmc_host.h"
#include "driver/gpio.h"
#include "diskio_impl.h"
#include <stdlib.h>
#include <string.h>

/* Single native controller, one board-declared slot, SD memory only.
 * Board supplies fixed 3.3V signalling with required external pullups.
 * No 1.8V switching, eMMC, UHS, SDIO, automatic format or hotplug. */
#ifdef EG_SDMMC_LDO4
#include "esp_ldo_regulator.h"
#include "freertos/task.h"
#define CLAIM_MAX 8
#else
#define CLAIM_MAX 7
#endif
typedef struct {
    eg_sd_media_t media; /* first member for shared FatFs/diskio */
    eg_resources_t *resources;
    const eg_board_interface_t *interface;
    uint8_t owner;
#ifdef EG_SDMMC_LDO4
    esp_ldo_channel_handle_t supply;
#endif
    bool claimed, host_attempted, host_ready, slot_attempted;
} mmc_context_t;

static mmc_context_t mmc = {.media=EG_SD_MEDIA_INIT};

static unsigned width(const eg_board_interface_t *i)
{
    return i->pins.sdmmc.d1 == EG_BOARD_NO_PIN ? 1 : 4;
}

static void pins(const eg_board_interface_t *i, uint8_t out[6])
{
    out[0] = i->pins.sdmmc.clk;
    out[1] = i->pins.sdmmc.cmd;
    out[2] = i->pins.sdmmc.d0;
    out[3] = i->pins.sdmmc.d1;
    out[4] = i->pins.sdmmc.d2;
    out[5] = i->pins.sdmmc.d3;
}

static bool binding_valid(const eg_board_interface_t *i)
{
    if (!i || i->kind != EG_BOARD_SDMMC || i->instance > 1 ||
        eg_board_controller_mask(EG_BOARD_SDMMC) != (UINT16_C(1) << i->instance) ||
        i->rate < 400000 || i->rate > 20000000) return false;
    const char *target = eg_board_info()->target;
#if defined(EG_SDMMC_LDO4) || defined(EG_SDMMC_SHARED)
    if (!target || strcmp(target,"esp32p4") || i->instance != 0) return false;
#endif
    if (!target || (strcmp(target, "esp32s3") && strcmp(target, "esp32p4"))) return false;
    uint8_t p[6];
    pins(i, p);
    const unsigned count = width(i) == 4 ? 6 : 3;
    for (unsigned n = 0; n < 6; ++n) {
        if (n >= count) {
            if (p[n] != EG_BOARD_NO_PIN) return false;
            continue;
        }
        if (!eg_board_gpio_output_assignable(p[n])) return false;
        for (unsigned k = 0; k < n; ++k)
            if (p[n] == p[k]) return false;
    }
    if (!strcmp(target, "esp32p4") && i->instance == 0) {
        static const uint8_t fixed[] = {43, 44, 39, 40, 41, 42};
        for (unsigned n = 0; n < count; ++n)
            if (p[n] != fixed[n]) return false;
    }
    return true;
}

static size_t keys(const mmc_context_t *c, eg_resource_key_t out[CLAIM_MAX])
{
    uint8_t p[6];
    pins(c->interface, p);
    const unsigned count = width(c->interface) == 4 ? 6 : 3;
    out[0] = (eg_resource_key_t){EG_RESOURCE_SDMMC, c->interface->instance};
    for (unsigned n = 0; n < count; ++n)
        out[n + 1] = (eg_resource_key_t){EG_RESOURCE_GPIO, p[n]};
#ifdef EG_SDMMC_LDO4
    out[count+1] = (eg_resource_key_t){EG_RESOURCE_LDO, 4};
    return count + 2;
#else
    return count + 1;
#endif
}

/* In paired builds the coordinator claims and releases the slot separately. */
#ifdef EG_SDMMC_SHARED
#define FIRST_LOCAL_KEY 1
#else
#define FIRST_LOCAL_KEY 0
#endif

static bool owns(const mmc_context_t *c)
{
    if (!c->claimed) return false;
    eg_resource_key_t batch[CLAIM_MAX];
    size_t count = keys(c, batch);
    for (size_t n = 0; n < count; ++n)
        if (eg_resources_owner(c->resources, batch[n]) != c->owner) return false;
    return true;
}

static bool media_owns(const eg_sd_media_t *media)
{
#ifdef EG_SDMMC_SHARED
    if (!eg_sdmmc_live(0)) return false;
#endif
    return owns((const mmc_context_t *)media);
}

static esp_err_t claim(mmc_context_t *c)
{
    if (!binding_valid(c->interface) || c->claimed) return ESP_ERR_INVALID_STATE;
#ifndef EG_SDMMC_SHARED
    /* The SDK host is global, not two independent controllers. Require
     * both native slot claims idle (other slot not authorized in policy). */
    for (uint8_t n = 0; n < 2; ++n)
        if (eg_resources_owner(c->resources, (eg_resource_key_t){EG_RESOURCE_SDMMC, n})
            != EG_RESOURCE_NO_OWNER) return ESP_ERR_INVALID_STATE;
#endif
    eg_resource_key_t batch[CLAIM_MAX];
    size_t count = keys(c, batch);
    for (size_t n = FIRST_LOCAL_KEY; n < count; ++n)
        if (eg_resources_owner(c->resources, batch[n]) != EG_RESOURCE_NO_OWNER)
            return ESP_ERR_INVALID_STATE;
    if (!eg_resources_claim(c->resources, c->owner, batch + FIRST_LOCAL_KEY, count - FIRST_LOCAL_KEY))
        return ESP_ERR_INVALID_STATE;
    c->claimed = true;
    return ESP_OK;
}

static int pin_or_nc(uint8_t pin)
{
    return pin == EG_BOARD_NO_PIN ? GPIO_NUM_NC : pin;
}

static esp_err_t mmc_mount(void *ctx, bool writable)
{
    mmc_context_t *c = ctx;
    if (c->host_attempted || c->slot_attempted || c->media.card ||
        c->media.registered || c->media.fat.fs) return ESP_ERR_INVALID_STATE;
#ifndef EG_SDMMC_SHARED
    sdmmc_host_state_t state = {0};
    esp_err_t err = sdmmc_host_get_state(&state);
    if (err) return err;
    if (state.host_initialized || state.num_of_init_slots != 0)
        return ESP_ERR_INVALID_STATE; /* never adopt or stop foreign host */
#else
    esp_err_t err;
#endif
    err = ff_diskio_get_drive(&c->media.fat.drive);
    if (err) return err;
    err = claim(c);
    if (err) return err;
#ifdef EG_SDMMC_SHARED
    err = eg_sdmmc_transition(0, false);
    if (err) return err;
#endif
#ifdef EG_SDMMC_LDO4
    const esp_ldo_channel_config_t supply = {.chan_id=4, .voltage_mv=3300};
    err = esp_ldo_acquire_channel(&supply, &c->supply);
    if (err || !c->supply) {
#ifdef EG_SDMMC_SHARED
        if (!eg_sdmmc_cancel_sd_start()) c->host_attempted = true;
#endif
        return err ? err : ESP_ERR_INVALID_STATE;
    }
    vTaskDelay(pdMS_TO_TICKS(10) + 1);
#endif

    /* SDK v5.5.2 can enable the peripheral before host init fails, while
     * its public deinit refuses a host without an interrupt handle.
     * In that case retain claims rather than pretend rollback is proven. */
    c->host_attempted = true;
    err = sdmmc_host_init();
#ifdef EG_SDMMC_SHARED
    if (err) return eg_sdmmc_complete(0, err);
#endif
    if (err) return err;
    c->host_ready = true;

    const eg_board_interface_t *i = c->interface;
    const unsigned bus_width = width(i);
    const sdmmc_slot_config_t config = {
        .clk=i->pins.sdmmc.clk, .cmd=i->pins.sdmmc.cmd, .d0=i->pins.sdmmc.d0,
        .d1=pin_or_nc(i->pins.sdmmc.d1), .d2=pin_or_nc(i->pins.sdmmc.d2),
        .d3=pin_or_nc(i->pins.sdmmc.d3),
        .d4=GPIO_NUM_NC, .d5=GPIO_NUM_NC, .d6=GPIO_NUM_NC, .d7=GPIO_NUM_NC,
        .cd=SDMMC_SLOT_NO_CD, .wp=SDMMC_SLOT_NO_WP, .width=(uint8_t)bus_width, .flags=0
    };
    c->slot_attempted = true;
    err = sdmmc_host_init_slot(i->instance, &config);
#ifdef EG_SDMMC_SHARED
    err = eg_sdmmc_complete(0, err);
#endif
    if (err) return err;
    c->media.card = calloc(1, sizeof(*c->media.card));
    if (!c->media.card) return ESP_ERR_NO_MEM;
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = i->instance;
    host.max_freq_khz = (int)(i->rate / 1000);
    /* Explicitly omit DDR, 8-bit, voltage switching and SDIO-only aligned
     * workspace. Native read/write API provides alignment bounce if needed. */
    host.flags = SDMMC_HOST_FLAG_1BIT | SDMMC_HOST_FLAG_DEINIT_ARG;
    if (bus_width == 4) host.flags |= SDMMC_HOST_FLAG_4BIT;
    err = sdmmc_card_init(&host, c->media.card);
    if (err) return err;
    int actual = 0;
    err = sdmmc_host_get_real_freq(i->instance, &actual);
    if (err) return err;
    if (actual <= 0 || (uint32_t)actual > i->rate / 1000 ||
        !eg_sd_media_supported(&c->media)) return ESP_ERR_NOT_SUPPORTED;
    return eg_sd_media_mount(&c->media, writable, media_owns);
}

static esp_err_t mmc_unmount(void *ctx)
{
    mmc_context_t *c = ctx;
#ifdef EG_SDMMC_SHARED
    if (c->host_attempted && (!owns(c) || !eg_sdmmc_live(0))) return ESP_ERR_INVALID_STATE;
#else
    if (c->claimed && !owns(c)) return ESP_ERR_INVALID_STATE;
#endif
    esp_err_t err = eg_sd_media_detach(&c->media);
    if (err) return err;
    if (c->host_attempted && !c->host_ready) return ESP_ERR_INVALID_STATE;
    if (c->host_ready) {
        /* Never call global deinit: it resets BOTH slot GPIO contexts,
         * including the unused slot. V5.5.2 deinit_slot unwinds even a
         * failed slot setup; the last/only slot also powers down the host. */
        if (!c->slot_attempted) return ESP_ERR_INVALID_STATE;
#ifdef EG_SDMMC_SHARED
        err = eg_sdmmc_transition(0, true);
        if (err) return err;
        err = eg_sdmmc_complete(0, sdmmc_host_deinit_slot(0));
        if (err) return err;
#else
        err = sdmmc_host_deinit_slot(c->interface->instance);
        if (err) return err;
        sdmmc_host_state_t state = {0};
        err = sdmmc_host_get_state(&state);
        if (err || state.host_initialized || state.num_of_init_slots != 0)
            return err ? err : ESP_ERR_INVALID_STATE;
#endif
        c->host_ready = c->host_attempted = false;
    }
    if (c->slot_attempted) {
        /* SDK ignores individual gpio_reset_pin errors. Confirm every
         * active board pin resets before surrendering its ownership. */
        uint8_t p[6];
        pins(c->interface, p);
        const unsigned count = width(c->interface) == 4 ? 6 : 3;
        for (unsigned n = 0; n < count; ++n) {
            err = gpio_reset_pin((gpio_num_t)p[n]);
            if (err) return err;
        }
        c->slot_attempted = false;
    }
#ifdef EG_SDMMC_LDO4
    if (c->supply) {
        err = esp_ldo_release_channel(c->supply);
        if (err) return err;
        c->supply = NULL;
    }
#endif
    free(c->media.card);
    c->media.card = NULL;
    if (c->claimed) {
        eg_resource_key_t batch[CLAIM_MAX];
        size_t count = keys(c, batch);
        if (!eg_resources_release(c->resources, c->owner, batch + FIRST_LOCAL_KEY, count - FIRST_LOCAL_KEY))
            return ESP_ERR_INVALID_STATE;
        c->claimed = false;
    }
    return ESP_OK;
}

static const eg_storage_ops_t lifecycle = {.mount=mmc_mount, .unmount=mmc_unmount};
static const eg_storage_provider_t provider = {
    .ops=&lifecycle, .context=&mmc, .id=EG_STORAGE_SDMMC_VOLUME, .kind=EG_STORAGE_SDMMC,
    .capabilities=EG_STORAGE_READ | EG_STORAGE_WRITE | EG_STORAGE_REMOVABLE,
    .filesystem=&eg_fat_fs_ops
};

const eg_storage_provider_t *eg_storage_sdmmc_provider(eg_resources_t *resources, uint8_t owner)
{
#ifdef EG_SDMMC_SHARED
    if (!eg_sdmmc_storage_bound(resources, owner) || !eg_board_has_companion()) return NULL;
#endif
    if (!resources || owner >= EG_RESOURCE_OWNER_LIMIT || mmc.resources ||
        eg_board_info()->schema_version != 2 || !eg_board_info()->routing_verified ||
        eg_board_init() != ESP_OK) return NULL;
    size_t count = 0, interface_count = 0;
    const eg_board_device_t *devices = eg_board_devices(&count);
    const eg_board_interface_t *interfaces = eg_board_interfaces(&interface_count);
    const eg_board_device_t *device = NULL;
    for (size_t n = 0; n < count; ++n) {
        if (strcmp(devices[n].driver, "storage-sdmmc")) continue;
        if (device || devices[n].kind != EG_BOARD_SDMMC) return NULL;
        device = &devices[n];
    }
    if (!device || !interfaces || device->interface_index >= interface_count) return NULL;
    const eg_board_interface_t *i = &interfaces[device->interface_index];
    if (!binding_valid(i)) return NULL;
    for (size_t n = 0; n < count; ++n)
        if (&devices[n] != device && devices[n].interface_index == device->interface_index)
            return NULL;
    mmc.resources = resources;
    mmc.owner = owner;
    mmc.interface = i;
    return &provider;
}
