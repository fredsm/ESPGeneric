#pragma once
#include "eg_config.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_PRESENTATION_CONFIG_WIRE_SIZE 8
typedef struct { uint16_t timeout_seconds; uint8_t brightness; } eg_presentation_config_t;
typedef struct {
    eg_presentation_config_t value;
    eg_config_status_t status;
    int32_t error;
} eg_presentation_config_state_t;
/* Independent key; no core schema change or implicit writes.
 * Timeout zero disables automatic standby. Nonzero: 5..3600 seconds. */
eg_presentation_config_t eg_presentation_config_defaults(void);
bool eg_presentation_config_valid(eg_presentation_config_t value);
bool eg_presentation_config_encode(eg_presentation_config_t value, uint8_t wire[8]);
eg_config_status_t eg_presentation_config_decode(const uint8_t wire[8], eg_presentation_config_t *value);
void eg_presentation_config_load(eg_presentation_config_state_t *state);
eg_config_save_result_t eg_presentation_config_save(eg_presentation_config_state_t *state,
    const eg_config_state_t *core, eg_presentation_config_t value);
#ifdef __cplusplus
}
#endif
