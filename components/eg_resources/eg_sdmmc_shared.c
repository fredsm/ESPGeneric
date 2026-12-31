#include "eg_sdmmc_shared.h"
#include "eg_sdmmc_slots.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdatomic.h>

/* Exactly one physical host. Do not reset this state on a manager restart
 * with outstanding claims. The SDK count alone cannot identify slots. */
static eg_sdmmc_slots_t slots;
static eg_resources_t *registry;
static uint8_t owners[2];
enum { IDLE, INIT_SD, INIT_C6, STOP_SD, STOP_C6, BUSY, DONE, FAILED };
static atomic_int permit;
/* IDF serializes requests against each other, but not against slot setup,
 * card negotiation (clock/width changes) or teardown. Negotiation itself
 * issues transactions on the calling task, so the lock must be recursive.
 * Never hold it while waiting for a Hosted worker to connect or exit. */
static StaticSemaphore_t lock_storage;
static SemaphoreHandle_t bus;
static unsigned enabled; /* protected by bus */
static atomic_bool blocked;

static bool enter(void)
{
    return bus && xSemaphoreTakeRecursive(bus, portMAX_DELAY) == pdTRUE;
}

static void leave(void)
{
    xSemaphoreGiveRecursive(bus);
}

bool eg_sdmmc_bind(eg_resources_t *r, uint8_t storage, uint8_t hosted)
{
    if (!r || r->policy.controllers[EG_RESOURCE_SDMMC-1] != 3 ||
        storage == hosted || storage >= EG_RESOURCE_OWNER_LIMIT || hosted >= EG_RESOURCE_OWNER_LIMIT ||
        slots.active || slots.pending || slots.uncertain || !eg_sdmmc_owned(&slots, r)) return false;
    if (!bus) bus = xSemaphoreCreateRecursiveMutexStatic(&lock_storage);
    if (!bus) return false;
    registry = r;
    owners[0] = storage;
    owners[1] = hosted;
    return true;
}

bool eg_sdmmc_storage_bound(eg_resources_t *r, uint8_t owner)
{
    return r && registry == r && owner == owners[0];
}

bool eg_sdmmc_live(unsigned slot)
{
    return slot < 2 && (slots.active & (1u << slot)) && !slots.uncertain &&
           !slots.pending && eg_sdmmc_owned(&slots, registry);
}

esp_err_t eg_sdmmc_transition(unsigned slot, bool stop)
{
    if (!registry || slot > 1 || slots.pending || slots.uncertain) return ESP_ERR_INVALID_STATE;
    sdmmc_host_state_t state = {0};
    esp_err_t err = sdmmc_host_get_state(&state);
    if (err) {
        if (slots.active) {
            slots.uncertain = true;
            atomic_store(&blocked, true);
        }
        return err;
    }
    if (!eg_sdmmc_begin(&slots, registry, owners[slot], slot, stop,
                        state.host_initialized, state.num_of_init_slots)) {
        if (slots.uncertain) atomic_store(&blocked, true);
        return ESP_ERR_INVALID_STATE;
    }
    atomic_store(&permit, (stop ? STOP_SD : INIT_SD) + (int)slot);
    return ESP_OK;
}

bool eg_sdmmc_cancel_sd_start(void)
{
    int expected = INIT_SD;
    if (!atomic_compare_exchange_strong(&permit, &expected, IDLE)) return false;
    sdmmc_host_state_t state = {0};
    bool unchanged = sdmmc_host_get_state(&state) == ESP_OK;
    eg_sdmmc_finish(&slots, registry, owners[0], 0, false, unchanged,
                    state.host_initialized, state.num_of_init_slots);
    if (slots.uncertain) atomic_store(&blocked, true);
    return !slots.pending && !slots.uncertain;
}

esp_err_t eg_sdmmc_complete(unsigned slot, esp_err_t result)
{
    if (slot > 1 || slots.pending != (1u << slot)) return ESP_ERR_INVALID_STATE;
    int phase = atomic_exchange(&permit, IDLE);
    sdmmc_host_state_t state = {0};
    esp_err_t err = sdmmc_host_get_state(&state);
    /* A native setup failure may leave DMA or pins configured even if
     * the count is unchanged. Never deinit an uncounted second slot. */
    bool ok = !err && !result && phase == DONE;
    if (!eg_sdmmc_finish(&slots, registry, owners[slot], slot, ok, false,
                         state.host_initialized, state.num_of_init_slots)) {
        atomic_store(&blocked, true);
        return result ? result : (err ? err : ESP_ERR_INVALID_STATE);
    }
    return ESP_OK;
}

/* GNU ld wraps calls only in the paired composition. Consume each permit
 * once. Reject spontaneous restarts and cross-slot or duplicate cleanup.
 * In particular, global SDK teardown resets the peer's GPIO context. */
esp_err_t __real_sdmmc_host_init_slot(int slot, const sdmmc_slot_config_t *cfg);
esp_err_t __real_sdmmc_host_deinit_slot(int slot);
esp_err_t __real_sdmmc_host_do_transaction(int slot, sdmmc_command_t *cmd);
esp_err_t __real_sdmmc_card_init(const sdmmc_host_t *host, sdmmc_card_t *card);

esp_err_t __wrap_sdmmc_host_do_transaction(int slot, sdmmc_command_t *cmd)
{
    if ((unsigned)slot > 1 || !enter()) return ESP_ERR_INVALID_STATE;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!atomic_load(&blocked) && (enabled & (1u << slot)))
        err = __real_sdmmc_host_do_transaction(slot, cmd);
    leave();
    return err;
}

esp_err_t __wrap_sdmmc_card_init(const sdmmc_host_t *host, sdmmc_card_t *card)
{
    if (host && (host->flags & SDMMC_HOST_FLAG_SPI)) return __real_sdmmc_card_init(host, card);
    if (!host || (unsigned)host->slot > 1 || !enter()) return ESP_ERR_INVALID_STATE;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!atomic_load(&blocked) && (enabled & (1u << host->slot)))
        err = __real_sdmmc_card_init(host, card);
    leave();
    return err;
}

esp_err_t __wrap_sdmmc_host_init_slot(int slot, const sdmmc_slot_config_t *cfg)
{
    if ((unsigned)slot > 1 || !cfg) return ESP_ERR_INVALID_ARG;
    int expected = INIT_SD + slot;
    if (!atomic_compare_exchange_strong(&permit, &expected, BUSY)) return ESP_ERR_INVALID_STATE;
    if (!enter()) return ESP_ERR_INVALID_STATE;
    esp_err_t err = __real_sdmmc_host_init_slot(slot, cfg);
    if (!err) enabled |= 1u << slot;
    else atomic_store(&blocked, true);
    atomic_store(&permit, err ? FAILED : DONE);
    leave();
    return err;
}

esp_err_t __wrap_sdmmc_host_deinit_slot(int slot)
{
    if ((unsigned)slot > 1) return ESP_ERR_INVALID_ARG;
    int expected = STOP_SD + slot;
    if (!atomic_compare_exchange_strong(&permit, &expected, BUSY)) return ESP_ERR_INVALID_STATE;
    if (!enter()) return ESP_ERR_INVALID_STATE;
    enabled &= ~(1u << slot);
    esp_err_t err = __real_sdmmc_host_deinit_slot(slot);
    if (err) atomic_store(&blocked, true);
    atomic_store(&permit, err ? FAILED : DONE);
    leave();
    return err;
}

esp_err_t __wrap_sdmmc_host_deinit(void)
{
    /* The SD driver always calls the explicit slot API. */
    return __wrap_sdmmc_host_deinit_slot(1);
}
