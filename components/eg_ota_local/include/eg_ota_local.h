#pragma once
#include "eg_ota_stream.h"
#include "eg_fs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Explicit same-owner-task install from two canonical volume-relative files
 * on one ALREADY mounted volume. Read-only, no implicit mount/format,
 * remount, delete, rename, or automatic discovery. Owner ID must be reserved
 * for OTA, with no existing handles. Other owners remain untouched.
 * Caller-owned scratch and both paths outlive the call. Offline signed
 * firmware only; success leaves STAGED, never consumed or activated. */
esp_err_t eg_ota_local_install(eg_ota_t *ota,eg_storage_t *storage,uint8_t owner,
    uint8_t volume,const char *manifest_path,const char *image_path,
    void *scratch,size_t scratch_bytes,eg_ota_stream_result_t *result);

#ifdef __cplusplus
}
#endif
