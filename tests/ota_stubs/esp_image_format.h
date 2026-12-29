#pragma once
#include <stdint.h>
#include "esp_err.h"
typedef uint16_t esp_chip_id_t;
#define ESP_CHIP_ID_ESP32S3 9
#define ESP_CHIP_ID_ESP32P4 18
#define ESP_IMAGE_HEADER_MAGIC 0xe9
#define ESP_IMAGE_MAX_SEGMENTS 16
#define ESP_IMAGE_HASH_LEN 32
typedef struct {
    uint8_t magic,segment_count,unused1[10];
    esp_chip_id_t chip_id;
    uint8_t unused2[9],hash_appended;
} esp_image_header_t;
_Static_assert(sizeof(esp_image_header_t)==24,"header size");
typedef struct {uint32_t offset,size;} esp_partition_pos_t;
typedef struct {uint32_t image_len;} esp_image_metadata_t;
esp_err_t esp_image_get_metadata(const esp_partition_pos_t *,esp_image_metadata_t *);
