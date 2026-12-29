#pragma once
#include "eg_management.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_TIME_MIN_US UINT64_C(946684800000000)
#define EG_TIME_END_US UINT64_C(4102444800000000)
#define EG_TIME_SAMPLE_MAX_AGE_US UINT64_C(2000000)
typedef enum {EG_TIME_NONE,EG_TIME_MANUAL,EG_TIME_RTC,EG_TIME_GNSS,EG_TIME_SNTP} eg_time_source_t;
typedef struct {uint64_t epoch_us,sampled_us;uint8_t source;} eg_time_sample_t;
typedef struct {uint64_t epoch_us,synced_us;uint8_t source;bool initialized,valid;} eg_time_t;
typedef struct {uint64_t epoch_us,age_us;uint8_t source;bool valid;} eg_time_status_t;
/* Trusted owner-task ingress only. An explicit observation is NOT proof
 * of source authenticity. Reject stale/future/invalid UTC before setting
 * native wall clock. Deadline and uptime clock are never modified. */
esp_err_t eg_time_init(eg_time_t *);
void eg_time_shutdown(eg_time_t *);
esp_err_t eg_time_accept(eg_time_t *,const eg_time_sample_t *,uint64_t now);
esp_err_t eg_time_status(const eg_time_t *,uint64_t now,eg_time_status_t *);
/* Native backend internal contract; no automatic SNTP setter. */
esp_err_t eg_time_native_set(uint64_t epoch_us);
esp_err_t eg_time_native_get(uint64_t *epoch_us);
#define EG_MGMT_OP_TIME UINT16_C(6)
#define EG_MGMT_OP_TIME_SET UINT16_C(7)
esp_err_t eg_time_management_status(void *,const uint8_t *,size_t,eg_management_value_t *);
esp_err_t eg_time_management_set(void *,const uint8_t *,size_t,eg_management_value_t *);
#ifdef __cplusplus
}
#endif
