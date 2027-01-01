#pragma once
/* Minimal host stub of the IDF functions used by eg_memory.c only. */
#include <stddef.h>
#include <stdint.h>

#define MALLOC_CAP_INTERNAL (1u << 0)
#define MALLOC_CAP_SPIRAM (1u << 1)
#define MALLOC_CAP_8BIT (1u << 2)
#define MALLOC_CAP_DMA (1u << 3)
void *heap_caps_aligned_alloc(size_t alignment, size_t size, uint32_t caps);
void *heap_caps_malloc(size_t bytes, uint32_t caps);
void heap_caps_free(void *p);
typedef struct {
    size_t total_free_bytes, minimum_free_bytes, largest_free_block;
} multi_heap_info_t;
void heap_caps_get_info(multi_heap_info_t *info, uint32_t caps);
size_t heap_caps_get_total_size(uint32_t caps);
