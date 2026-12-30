#pragma once
#include "eg_fs.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_FW_SD_MANIFEST 148u
#define EG_FW_SD_CHUNK 1024u
typedef esp_err_t (*eg_fw_sd_admit_t)(const uint8_t manifest[EG_FW_SD_MANIFEST]);
typedef esp_err_t (*eg_fw_sd_sink_t)(void *,const uint8_t *,size_t);
typedef esp_err_t (*eg_fw_sd_stream_t)(void *,uint32_t,uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_sink_t,void *);
typedef struct {uint32_t bytes;esp_err_t cleanup_error;bool published;} eg_fw_sd_result_t;
/* Trusted owner-task calls. Only the one removable, idle SD volume is
 * eligible. No formatting, overwrite, deletion of prior release/backup,
 * boot selection or raw application flash operations. Caller scratch is
 * borrowed. Admission must authenticate and enforce release policy. */
esp_err_t eg_firmware_sd_stage(eg_storage_t *,uint8_t owner,const uint8_t manifest[EG_FW_SD_MANIFEST],
    eg_fw_sd_admit_t,eg_fw_sd_stream_t,void *,uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_result_t *);
esp_err_t eg_firmware_sd_verify(eg_storage_t *,uint8_t owner,eg_fw_sd_admit_t,
    uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_result_t *);
#ifdef __cplusplus
}
#endif
