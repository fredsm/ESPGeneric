#pragma once
#include "eg_ota_activation.h"
#include "eg_management.h"
#include "eg_lifecycle.h"
#define EG_MGMT_OP_OTA_STATUS UINT16_C(20)
#define EG_MGMT_OP_OTA_PUBLIC_STATUS UINT16_C(22)
#define EG_MGMT_OP_OTA_COMMAND UINT16_C(21)
#define EG_OTA_MANAGE_STATUS_BYTES 32
#define EG_OTA_MANAGE_COMMAND_BYTES 5
enum { EG_OTA_CMD_CANCEL, EG_OTA_CMD_ACTIVATE, EG_OTA_CMD_ACCEPT, EG_OTA_CMD_REJECT };
typedef struct {
    eg_ota_t *ota;
    const eg_lifecycle_t *lifecycle;
} eg_ota_management_t;
/* Local trusted caller only. Explicit healthy decision and normal boot
 * required for acceptance; no automatic restart. */
esp_err_t eg_ota_manage_status(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_ota_manage_public_status(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_ota_manage_command(void *,const uint8_t *,size_t,eg_management_value_t *);
bool eg_ota_manage_restart_ready(const eg_ota_management_t *);
