#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *project, *version, *sdk;
    uint32_t reset_reason;
    uint8_t device_id[6];
    bool device_id_valid;
} eg_system_info_t;

/* Read-only build and silicon identity; no NVS, network or allocations. */
int32_t eg_system_init(void);
const eg_system_info_t *eg_system_info(void);
uint64_t eg_system_uptime_us(void);

#ifdef __cplusplus
}
#endif
