#pragma once
#include "eg_ota.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_OTA_STREAM_BUFFER_BYTES 1024u

/* Trusted synchronous owner-task source. Open is invoked only after signed
 * admission, with exact authenticated payload size. Close is called once
 * after EVERY attempted open, including failure, and must safely unwind
 * partial acquisition. Close success confirms no owned resource remains.
 * Read reports 0 only at EOF, <= requested capacity, and may return short
 * reads. An error stops the transfer; partial bytes on error are discarded.
 * No re-entry into OTA or lifecycle or retained caller buffer. */
typedef struct {
    esp_err_t (*open)(void *context,uint32_t image_bytes);
    esp_err_t (*read)(void *context,void *buffer,size_t capacity,size_t *received);
    esp_err_t (*close)(void *context);
    void *context;
} eg_ota_stream_source_t;
typedef struct {
    uint32_t token,image_bytes,written_bytes;
    esp_err_t error,cleanup_error;
} eg_ota_stream_result_t;

/* Explicit owner task, no background operation, no inherited resource
 * ownership. Scratch capacity >=1024; only the first 1024 bytes are used.
 * No unsigned or caller-provided trust key override. Close before finish;
 * success means authenticated STAGED, never activation. */
esp_err_t eg_ota_stream_install(eg_ota_t *ota,const uint8_t *manifest,size_t manifest_bytes,
    const eg_ota_stream_source_t *source,void *scratch,size_t scratch_bytes,
    eg_ota_stream_result_t *result);

#ifdef __cplusplus
}
#endif
