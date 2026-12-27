#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t total, free, minimum_free, largest_free;
} eg_memory_pool_t;

typedef struct {
    eg_memory_pool_t internal, psram;
} eg_memory_info_t;

/* On-demand SDK heap snapshot. Only byte-addressable heaps; totals are
 * registered heap capacity, not physical RAM. Pools are disjoint. */
void eg_memory_snapshot(eg_memory_info_t *info);

#ifdef __cplusplus
}
#endif
