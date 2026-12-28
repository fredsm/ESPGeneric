#pragma once
#include "eg_sensor_i2c.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Port numbers 0..15 are local to this expander, never native GPIO numbers.
 * An exclusive parent session may lend explicit per-pin leases to owners.
 * Direction and initial output levels come only from the verified board. */
typedef struct {
    eg_sensor_i2c_t io;
    uint8_t owners[16];
    uint16_t enabled_outputs;
    bool fault;
} eg_mcp23017_t;
esp_err_t eg_mcp23017_open(void *context,const eg_board_device_t *device,uint8_t owner);
esp_err_t eg_mcp23017_claim(eg_mcp23017_t *s,uint8_t owner,uint8_t pin,bool output);
esp_err_t eg_mcp23017_read(eg_mcp23017_t *s,uint8_t owner,uint8_t pin,bool *level);
esp_err_t eg_mcp23017_write(eg_mcp23017_t *s,uint8_t owner,uint8_t pin,bool level);
esp_err_t eg_mcp23017_release(eg_mcp23017_t *s,uint8_t owner,uint8_t pin);
esp_err_t eg_mcp23017_close(void *context);
#define EG_MCP23017_PROVIDER {.driver="gpio-mcp23017",.kind=EG_BOARD_I2C,.open=eg_mcp23017_open,.close=eg_mcp23017_close}
#ifdef __cplusplus
}
#endif
