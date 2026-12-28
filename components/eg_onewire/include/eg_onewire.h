#pragma once
#include "eg_driver.h"
#include "freertos/FreeRTOS.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_ONEWIRE_MAX_BYTES 16u
/* Dedicated verified externally pulled-up open-drain GPIO. Standard speed,
 * externally powered devices only; no strong pull-up, search or worker.
 * Caller owns the task and shares no live handle. */
typedef struct { eg_driver_t driver; portMUX_TYPE timing; bool fault; } eg_onewire_t;
esp_err_t eg_onewire_open(eg_onewire_t *s,eg_resources_t *resources,uint8_t owner,
                          const char *device_id,const char *driver_id);
esp_err_t eg_onewire_reset(eg_onewire_t *s);
esp_err_t eg_onewire_write(eg_onewire_t *s,const uint8_t *data,size_t count);
esp_err_t eg_onewire_read(eg_onewire_t *s,uint8_t *data,size_t count);
esp_err_t eg_onewire_read_bit(eg_onewire_t *s,bool *bit);
uint8_t eg_onewire_crc8(const uint8_t *data,size_t count);
esp_err_t eg_onewire_close(eg_onewire_t *s);
#ifdef __cplusplus
}
#endif
