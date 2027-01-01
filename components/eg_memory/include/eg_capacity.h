#pragma once
#include "eg_memory.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t flash_bytes, psram_bytes;
    size_t internal_reserve, psram_reserve;
    uint8_t flash_mb, enabled_mb;
    int8_t installed_mb; /* -1 for unknown */
    bool exact_flash, optional_psram;
} eg_capacity_input_t;

enum {
    EG_CAPACITY_FLASH = 1, EG_CAPACITY_INTERNAL = 2, EG_CAPACITY_PSRAM = 4,
    EG_CAPACITY_MISSING = 8, EG_CAPACITY_RESERVE = 16
};

typedef struct {
    size_t internal, psram; /* stable usable bases after boot costs and reserves */
    unsigned faults;
} eg_capacity_t;

bool eg_capacity_validate(eg_capacity_t *out, const eg_capacity_input_t *input,
                          const eg_memory_info_t *heap);
bool eg_capacity_probe(eg_capacity_t *out, eg_capacity_input_t *input);
#ifdef __cplusplus
}
#endif
