#include "eg_capacity.h"
#include "eg_board_generated.h"
#include "eg_features_generated.h"
#include "esp_flash.h"
#if CONFIG_SPIRAM
#include "esp_psram.h"
#endif

bool eg_capacity_probe(eg_capacity_t *out, eg_capacity_input_t *in)
{
    *in = (eg_capacity_input_t){
        .flash_mb = EG_BOARD_FLASH_MB, .enabled_mb = EG_BOARD_PSRAM_MB,
#ifdef EG_BOARD_INSTALLED_PSRAM_MB
        .installed_mb = EG_BOARD_INSTALLED_PSRAM_MB, .exact_flash = true,
#else
        .installed_mb = -1,
#endif
#ifdef EG_MEMORY_OPTIONAL_PSRAM
        .optional_psram = true,
#endif
#ifdef EG_MEMORY_INTERNAL_RESERVE
        .internal_reserve = EG_MEMORY_INTERNAL_RESERVE,
        .psram_reserve = EG_MEMORY_PSRAM_RESERVE,
#endif
    };
    if (esp_flash_get_physical_size(NULL, &in->flash_bytes) != ESP_OK)
        in->flash_bytes = 0;
#if CONFIG_SPIRAM
    if (esp_psram_is_initialized()) in->psram_bytes = esp_psram_get_size();
#endif
    eg_memory_info_t heap;
    eg_memory_snapshot(&heap);
    return eg_capacity_validate(out, in, &heap);
}
