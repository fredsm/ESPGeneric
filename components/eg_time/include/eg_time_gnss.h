#pragma once
#include "eg_time.h"
#include "eg_gnss.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Borrow a live receiver snapshot. No receiver commands or UART polling. */
esp_err_t eg_time_gnss_observe(const eg_gnss_t *,eg_time_sample_t *);
#ifdef __cplusplus
}
#endif
