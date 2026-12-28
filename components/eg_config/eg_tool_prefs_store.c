#include "eg_tool_prefs.h"
#include "nvs.h"
#include "nvs_flash.h"
#define PARTITION "eg_config"
#define NAMESPACE "core"
#define KEY "toolprefs"

static void fail(eg_tool_prefs_state_t *state, esp_err_t error)
{
    state->status = EG_CONFIG_UNAVAILABLE;
    state->error = error;
}

void eg_tool_prefs_load(eg_tool_prefs_state_t *state)
{
    *state = (eg_tool_prefs_state_t){.value = eg_tool_prefs_defaults(), .status = EG_CONFIG_DEFAULTS};
    esp_err_t error = nvs_flash_init_partition(PARTITION);
    if (error != ESP_OK) { fail(state, error); return; }
    nvs_handle_t handle;
    error = nvs_open_from_partition(PARTITION, NAMESPACE, NVS_READONLY, &handle);
    if (error == ESP_OK) {
        uint8_t wire[EG_TOOL_PREFS_WIRE_SIZE];
        size_t size = sizeof(wire);
        error = nvs_get_blob(handle, KEY, wire, &size);
        if (error == ESP_OK) {
            state->status = size == sizeof(wire)
                ? eg_tool_prefs_decode(wire, &state->value) : EG_CONFIG_INVALID;
        } else if (error == ESP_ERR_NVS_INVALID_LENGTH || error == ESP_ERR_NVS_TYPE_MISMATCH) {
            state->status = EG_CONFIG_INVALID;
            state->error = error;
        } else if (error != ESP_ERR_NVS_NOT_FOUND) fail(state, error);
        nvs_close(handle);
    } else if (error != ESP_ERR_NVS_NOT_FOUND) fail(state, error);

    error = nvs_flash_deinit_partition(PARTITION);
    if (error != ESP_OK) fail(state, error);
}

eg_config_save_result_t eg_tool_prefs_save(eg_tool_prefs_state_t *state,
    const eg_config_state_t *core, eg_tool_prefs_t value)
{
    uint8_t wire[EG_TOOL_PREFS_WIRE_SIZE];
    if (!eg_tool_prefs_encode(value, wire)) return EG_SAVE_INVALID;
    if (!state || !core || !eg_config_writable(core) ||
        (state->status!=EG_CONFIG_DEFAULTS && state->status!=EG_CONFIG_LOADED) ||
        !eg_tool_prefs_valid(state->value)) return EG_SAVE_BLOCKED;
    if (state->value.disabled_addons==value.disabled_addons && state->value.columns==value.columns && state->value.rows==value.rows)
        return EG_SAVE_UNCHANGED;

    esp_err_t error = nvs_flash_init_partition(PARTITION);
    if (error != ESP_OK) { fail(state, error); return EG_SAVE_IO; }
    nvs_handle_t handle;
    error = nvs_open_from_partition(PARTITION, NAMESPACE, NVS_READWRITE, &handle);
    if (error == ESP_OK) {
        error = nvs_set_blob(handle, KEY, wire, sizeof(wire));
        if (error == ESP_OK) error = nvs_commit(handle);
        nvs_close(handle);
    }
    const esp_err_t cleanup = nvs_flash_deinit_partition(PARTITION);
    if (error == ESP_OK) error = cleanup;
    if (error != ESP_OK) { fail(state, error); return EG_SAVE_IO; }
    state->value = value;
    state->status = EG_CONFIG_LOADED;
    state->error = ESP_OK;
    return EG_SAVE_OK;
}
