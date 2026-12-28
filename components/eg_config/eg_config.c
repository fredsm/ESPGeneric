#include "eg_config.h"

eg_config_t eg_config_defaults(void) { return (eg_config_t){0, 1, 0}; }

bool eg_config_valid(eg_config_t value)
{
    return value.safe_boot <= 1 && value.boot_report <= 1 && value.power_saving <= 1;
}

bool eg_config_encode(eg_config_t value, uint8_t wire[EG_CONFIG_WIRE_SIZE])
{
    if (!eg_config_valid(value)) return false;
    wire[0] = 'E'; wire[1] = 'G'; wire[2] = value.power_saving ? EG_CONFIG_SCHEMA : 1;
    wire[3] = EG_CONFIG_WIRE_SIZE;
    wire[4] = value.safe_boot; wire[5] = value.boot_report;
    wire[6] = value.power_saving; wire[7] = 0;
    return true;
}

eg_config_status_t eg_config_decode(const uint8_t wire[EG_CONFIG_WIRE_SIZE],
                                   eg_config_t *value)
{
    if (wire[0] != 'E' || wire[1] != 'G') return EG_CONFIG_INVALID;
    if (wire[2] != 1 && wire[2] != EG_CONFIG_SCHEMA) return EG_CONFIG_UNSUPPORTED;
    const eg_config_t candidate = {wire[4], wire[5], wire[6]};
    if (wire[3] != EG_CONFIG_WIRE_SIZE || (wire[2] == 1 && wire[6]) || wire[7] ||
        !eg_config_valid(candidate)) return EG_CONFIG_INVALID;
    *value = candidate;
    return EG_CONFIG_LOADED;
}

bool eg_config_writable(const eg_config_state_t *state)
{
    return eg_config_valid(state->value) &&
           (state->status == EG_CONFIG_LOADED || state->status == EG_CONFIG_DEFAULTS);
}

bool eg_config_safe_requested(const eg_config_state_t *state)
{
    return !eg_config_writable(state) || state->value.safe_boot != 0;
}
