#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "eg_config.h"
#include "eg_console.h"
#include "nvs_flash.h"

static uint8_t flash[32], staged[EG_CONFIG_WIRE_SIZE];
static size_t flash_size;
static bool mounted, opened, writable, exists;
static esp_err_t init_error, open_error, get_error, set_error, commit_error, deinit_error;
static unsigned mounts, unmounts, writes, commits;
esp_err_t nvs_flash_init_partition(const char *name)
{
    assert(!mounted && !opened && strcmp(name, "eg_config") == 0);
    ++mounts;
    if (init_error) return init_error;
    mounted = true;
    return ESP_OK;
}
esp_err_t nvs_flash_deinit_partition(const char *name)
{
    assert(mounted && !opened && strcmp(name, "eg_config") == 0);
    ++unmounts;
    mounted = false;
    return deinit_error;
}
esp_err_t nvs_open_from_partition(const char *part, const char *ns, nvs_open_mode_t mode, nvs_handle_t *h)
{
    assert(mounted && !opened && strcmp(part, "eg_config") == 0 && strcmp(ns, "core") == 0);
    if (open_error) return open_error;
    if (mode == NVS_READONLY && !exists) return ESP_ERR_NVS_NOT_FOUND;
    opened = true;
    writable = mode == NVS_READWRITE;
    *h = 1;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *size)
{
    assert(h == 1 && opened && !writable && strcmp(key, "settings") == 0);
    if (get_error) return get_error;
    if (!exists) return ESP_ERR_NVS_NOT_FOUND;
    if (*size < flash_size) return ESP_ERR_NVS_INVALID_LENGTH;
    memcpy(out, flash, flash_size);
    *size = flash_size;
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *data, size_t size)
{
    assert(h == 1 && opened && writable && strcmp(key, "settings") == 0 && size == sizeof(staged));
    ++writes;
    if (set_error) return set_error;
    memcpy(staged, data, size);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h)
{
    assert(h == 1 && opened && writable);
    ++commits;
    if (commit_error) return commit_error;
    memcpy(flash, staged, sizeof(staged));
    flash_size = sizeof(staged);
    exists = true;
    return ESP_OK;
}
void nvs_close(nvs_handle_t h)
{
    assert(h == 1 && opened);
    opened = false;
}
static void reset_store(void)
{
    exists = mounted = opened = writable = false;
    flash_size = 0;
    init_error = open_error = get_error = set_error = commit_error = deinit_error = 0;
    mounts = unmounts = writes = commits = 0;
}
static void test_config(void)
{
    eg_config_state_t state;
    reset_store();
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_DEFAULTS && !state.value.safe_boot && state.value.boot_report && !state.value.power_saving);
    assert(!eg_config_safe_requested(&state) && eg_config_writable(&state));
    assert(mounts == 1 && unmounts == 1 && !writes && !commits);
    assert(eg_config_save(&state, state.value) == EG_SAVE_UNCHANGED && mounts == 1);
    assert(eg_config_save(&state, (eg_config_t){2,1,0}) == EG_SAVE_INVALID && mounts == 1);
    const eg_config_t next = {1,0,0};
    assert(eg_config_save(&state, next) == EG_SAVE_OK);
    assert(state.status == EG_CONFIG_LOADED && eg_config_safe_requested(&state));
    assert(writes == 1 && commits == 1 && mounts == 2 && unmounts == 2);
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_LOADED && state.value.safe_boot && !state.value.boot_report);
    assert(eg_config_save(&state, eg_config_defaults()) == EG_SAVE_OK);
    eg_config_load(&state);
    assert(!eg_config_safe_requested(&state) && state.value.boot_report);
    flash[2] = 99;
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_UNSUPPORTED && eg_config_safe_requested(&state));
    assert(eg_config_save(&state, next) == EG_SAVE_BLOCKED && writes == 2);
    flash[2] = 1;
    flash[6] = 1;
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_INVALID && !eg_config_writable(&state));
    assert(eg_config_save(&state, next) == EG_SAVE_BLOCKED && writes == 2);
    flash[6] = 0;
    flash_size = 9;
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_INVALID && eg_config_safe_requested(&state));
    flash_size = 8;
    get_error = ESP_ERR_NVS_TYPE_MISMATCH;
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_INVALID);
    get_error = 0;
    eg_config_load(&state);
    commit_error = -9;
    assert(eg_config_save(&state, next) == EG_SAVE_IO);
    assert(state.status == EG_CONFIG_UNAVAILABLE && state.error == -9 && !state.value.safe_boot);
    assert(eg_config_save(&state, next) == EG_SAVE_BLOCKED);
    assert(!mounted && !opened);
    /* Legacy record -> defaults for new boolean, no write. ON uses schema 2,
     * unchanged writes are skipped, normal settings writes preserve preference,
     * and OFF writes the downgrade-compatible schema 1 record. */
    reset_store();
    const uint8_t legacy[]={ 'E','G',1,8,0,1,0,0 };
    memcpy(flash,legacy,sizeof(legacy));flash_size=sizeof(legacy);exists=true;
    eg_config_load(&state);
    assert(state.status==EG_CONFIG_LOADED&&!state.value.power_saving&&!writes);
    eg_config_t saving=state.value;
    saving.power_saving=2;
    assert(eg_config_save(&state,saving)==EG_SAVE_INVALID&&!writes);
    saving.power_saving=1;
    assert(eg_config_save(&state,saving)==EG_SAVE_OK&&writes==1&&flash[2]==2&&flash[6]==1);
    eg_config_load(&state);
    assert(state.value.power_saving&&eg_config_writable(&state)&&!eg_config_safe_requested(&state));
    assert(eg_config_save(&state,state.value)==EG_SAVE_UNCHANGED&&writes==1);
    saving.boot_report=0;
    assert(eg_config_save(&state,saving)==EG_SAVE_OK&&writes==2);
    eg_config_load(&state);
    assert(state.value.power_saving&&!state.value.boot_report);
    flash[6]=2;
    eg_config_load(&state);
    assert(state.status==EG_CONFIG_INVALID&&eg_config_safe_requested(&state)&&!state.value.power_saving);
    flash[6]=1;
    eg_config_load(&state);
    saving=state.value;saving.safe_boot=1;
    assert(eg_config_save(&state,saving)==EG_SAVE_OK);
    eg_config_load(&state);
    assert(state.value.power_saving&&eg_config_safe_requested(&state));
    saving.power_saving=0;
    commit_error=-6;
    assert(eg_config_save(&state,saving)==EG_SAVE_IO&&state.value.power_saving);
    commit_error=0;
    eg_config_load(&state);
    assert(state.value.power_saving);
    assert(eg_config_save(&state,saving)==EG_SAVE_OK&&flash[2]==1&&!flash[6]);
    eg_config_load(&state);
    assert(!state.value.power_saving&&state.value.safe_boot&&!state.value.boot_report);

    reset_store();
    init_error = ESP_ERR_NVS_NO_FREE_PAGES;
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_UNAVAILABLE && eg_config_safe_requested(&state));
    assert(!writes && !commits && !unmounts);
    reset_store();
    deinit_error = -8;
    eg_config_load(&state);
    assert(state.status == EG_CONFIG_UNAVAILABLE && state.error == -8);
    reset_store();
    eg_config_load(&state);
    set_error = -7;
    assert(eg_config_save(&state, next) == EG_SAVE_IO);
    assert(!commits && !mounted && !opened);
}
static eg_console_command_t line(eg_console_parser_t *p, const char *s)
{
    while (*s) assert(eg_console_feed(p, (uint8_t)*s++) == EG_CONSOLE_NONE);
    return eg_console_feed(p, '\r');
}
static void test_console(void)
{
    eg_console_parser_t p = {0};
    assert(line(&p,"help") == EG_CONSOLE_HELP);
    assert(eg_console_feed(&p,'\n') == EG_CONSOLE_NONE);
    assert(line(&p,"config boot safe") == EG_CONSOLE_BOOT_SAFE);
    assert(line(&p,"config save") == EG_CONSOLE_SAVE);
    assert(line(&p,"config discard") == EG_CONSOLE_DISCARD);
    assert(line(&p,"memory") == EG_CONSOLE_MEMORY);
    assert(line(&p,"help extra") == EG_CONSOLE_INVALID);
    assert(line(&p,"helpx\b") == EG_CONSOLE_HELP);
    for (unsigned i = 0; i < EG_CONSOLE_LINE_SIZE + 10; ++i)
        assert(eg_console_feed(&p,'a') == EG_CONSOLE_NONE);
    assert(line(&p,"exit") == EG_CONSOLE_INVALID);
    assert(line(&p,"exit") == EG_CONSOLE_EXIT);
    assert(eg_console_feed(&p,27) == EG_CONSOLE_NONE);
    assert(line(&p,"help") == EG_CONSOLE_INVALID);
    assert(line(&p,"status") == EG_CONSOLE_STATUS);
    assert(eg_console_feed(&p,0) == EG_CONSOLE_NONE);
    assert(line(&p,"config save") == EG_CONSOLE_INVALID);
    assert(line(&p,"erase") == EG_CONSOLE_INVALID);
#ifdef EG_CONSOLE_STORAGE
    assert(line(&p,"storage") == EG_CONSOLE_STORAGE_STATUS);
#else
    assert(line(&p,"storage") == EG_CONSOLE_INVALID);
#endif
#ifdef EG_CONSOLE_CONNECTIVITY
    assert(line(&p,"connections") == EG_CONSOLE_CONNECTIONS);
#else
    assert(line(&p,"connections") == EG_CONSOLE_INVALID);
#endif
#ifdef EG_CONSOLE_POWER_ENABLED
    assert(line(&p,"power") == EG_CONSOLE_POWER);
    assert(line(&p,"config powersaving on") == EG_CONSOLE_POWER_SAVING_ON);
    assert(line(&p,"config powersaving off") == EG_CONSOLE_POWER_SAVING_OFF);
#else
    assert(line(&p,"power") == EG_CONSOLE_INVALID);
    assert(line(&p,"config powersaving on") == EG_CONSOLE_INVALID);
    assert(line(&p,"config powersaving off") == EG_CONSOLE_INVALID);
#endif
    assert(line(&p,"power on") == EG_CONSOLE_INVALID);
    assert(line(&p,"config powersaving performance") == EG_CONSOLE_INVALID);
    assert(line(&p,"connections on") == EG_CONSOLE_INVALID);
    assert(line(&p,"storage mount") == EG_CONSOLE_INVALID);
    assert(line(&p,"storage format") == EG_CONSOLE_INVALID);
    assert(line(&p,"storage read") == EG_CONSOLE_INVALID);
}
int main(void)
{
    test_config();
    test_console();
    puts("Configuration, NVS adapter and serial command parser tests passed");
    return 0;
}
