#include "eg_memory.h"
#include "esp_heap_caps.h"

static eg_memory_pool_t snapshot_pool(uint32_t caps)
{
    multi_heap_info_t heap = {0};
    heap_caps_get_info(&heap, caps);
    return (eg_memory_pool_t){
        .total = heap_caps_get_total_size(caps),
        .free = heap.total_free_bytes,
        .minimum_free = heap.minimum_free_bytes,
        .largest_free = heap.largest_free_block
    };
}

void eg_memory_snapshot(eg_memory_info_t *info)
{
    info->internal = snapshot_pool(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    info->psram = snapshot_pool(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
