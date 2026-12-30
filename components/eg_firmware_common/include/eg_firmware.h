#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "eg_lifecycle.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum { EG_FW_AB=1, EG_FW_SINGLE=2 } eg_firmware_strategy_t;
typedef enum { EG_FW_UNKNOWN, EG_FW_READY, EG_FW_WRITING, EG_FW_STAGED,
    EG_FW_TRIAL, EG_FW_RESTART_SELECTED, EG_FW_QUARANTINED } eg_firmware_phase_t;
enum { EG_FW_SLOT_A=0, EG_FW_SLOT_B=1, EG_FW_SLOT_RECOVERY=2, EG_FW_SLOT_UNKNOWN=UINT8_MAX };
typedef struct {
    uint8_t strategy, phase, running, boot;
    bool restart_ready;
} eg_firmware_status_t;

/* Explicit boot-local evidence from the trusted owner. Additional bits may
 * represent board/application-specific checks. No missing check is a pass. */
#define EG_FW_CHECK_SELF_TEST UINT32_C(1)
typedef struct {uint32_t required, passed, failed;} eg_firmware_health_t;
typedef enum { EG_FW_HEALTH_BLOCKED, EG_FW_HEALTH_WAITING,
    EG_FW_HEALTH_FAILED, EG_FW_HEALTH_READY } eg_firmware_health_state_t;
struct eg_firmware_backend;
/* Zero-initialize, bind once per boot using the selected strategy adapter;
 * never copy or reset after a metadata/cleanup error. Owner-task only. */
typedef struct {
    const struct eg_firmware_backend *backend;
    void *context;
    uint8_t flags;
} eg_firmware_t;

/* Read-only, on demand; no background polling. Unknown is fail-closed. */
esp_err_t eg_firmware_status(const eg_firmware_t *firmware,eg_firmware_status_t *out);
eg_firmware_health_state_t eg_firmware_health(const eg_lifecycle_t *lifecycle,const eg_firmware_health_t *health);
/* A/B requires the staged token + existing activation scratch. Single-slot
 * requires zero token and null/zero scratch; selects factory, never writes app. */
esp_err_t eg_firmware_activate(eg_firmware_t *firmware,const eg_lifecycle_t *lifecycle,
                                uint32_t token,void *scratch,size_t capacity);
esp_err_t eg_firmware_accept(eg_firmware_t *firmware,const eg_lifecycle_t *lifecycle,
                              const eg_firmware_health_t *health);
/* Explicit rejection; A/B selects rollback, single-slot selects recovery.
 * No implicit restart, SD installation, or downgrade authorization. */
esp_err_t eg_firmware_reject(eg_firmware_t *firmware,const eg_lifecycle_t *lifecycle);
bool eg_firmware_restart_ready(const eg_firmware_t *firmware);
#ifdef __cplusplus
}
#endif
