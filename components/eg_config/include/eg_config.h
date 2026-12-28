#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EG_CONFIG_SCHEMA 2
#define EG_CONFIG_WIRE_SIZE 8

typedef struct { uint8_t safe_boot, boot_report, power_saving; } eg_config_t;
typedef enum {
    EG_CONFIG_DEFAULTS, EG_CONFIG_LOADED, EG_CONFIG_INVALID,
    EG_CONFIG_UNSUPPORTED, EG_CONFIG_UNAVAILABLE
} eg_config_status_t;
typedef struct {
    eg_config_t value;
    eg_config_status_t status;
    int32_t error;
} eg_config_state_t;
typedef enum {
    EG_SAVE_OK, EG_SAVE_UNCHANGED, EG_SAVE_BLOCKED, EG_SAVE_INVALID, EG_SAVE_IO
} eg_config_save_result_t;

eg_config_t eg_config_defaults(void);
bool eg_config_valid(eg_config_t value);
bool eg_config_encode(eg_config_t value, uint8_t wire[EG_CONFIG_WIRE_SIZE]);
eg_config_status_t eg_config_decode(const uint8_t wire[EG_CONFIG_WIRE_SIZE],
                                   eg_config_t *value);
bool eg_config_writable(const eg_config_state_t *state);
bool eg_config_safe_requested(const eg_config_state_t *state);

/* Only this component owns the eg_config NVS partition. Single owner task;
 * no implicit write, erase, reformat, retry or automatic migration. */
void eg_config_load(eg_config_state_t *state);
eg_config_save_result_t eg_config_save(eg_config_state_t *state, eg_config_t value);

#ifdef __cplusplus
}
#endif
