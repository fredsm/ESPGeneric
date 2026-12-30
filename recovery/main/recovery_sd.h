#pragma once
#include "esp_err.h"
#ifndef EG_REC_SD_ROOT
#define EG_REC_SD_ROOT "/egsd"
#endif
#define EG_REC_SD_UPDATE EG_REC_SD_ROOT "/EGUPDATE"
#define EG_REC_SD_BACKUP EG_REC_SD_ROOT "/EGBACKUP"
#define EG_REC_SD_BACKUP2 EG_REC_SD_ROOT "/EGBACK2"
#define EG_REC_SD_TRIAL_KEY "sd_trial_v1"
#define EG_REC_SD_RESTORE_REQ EG_REC_SD_ROOT "/RESTORE.REQ"
#define EG_REC_SD_UPDATE_REQ EG_REC_SD_ROOT "/UPDATE.REQ"
esp_err_t eg_rec_sd_mount(void);
esp_err_t eg_rec_sd_unmount(void);
