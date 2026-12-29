#pragma once
#include "eg_time.h"
#include "eg_ds3231.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Borrow an already opened RTC session, never open/close or set hardware. */
esp_err_t eg_time_rtc_observe(eg_ds3231_t *,eg_time_sample_t *);
#ifdef __cplusplus
}
#endif
