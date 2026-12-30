#pragma once
#define ESP_APP_DESC_MAGIC_WORD 0xabcd5432u
typedef struct {char version[32];char project_name[32];} esp_app_desc_t;
const esp_app_desc_t *esp_app_get_description(void);
