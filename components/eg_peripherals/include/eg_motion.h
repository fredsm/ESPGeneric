#pragma once
#include "eg_peripherals.h"

/* Optional caller-driven event: compare two fresh acceleration observations
 * from the SAME device, axis frame and range. This is a change indicator
 * (including gravity/orientation changes), not an inertial fusion, speed,
 * position, hardware interrupt or wake detector. Does not cache anything. */
typedef struct {
    uint64_t sampled_us;
    uint32_t peak_delta_mg;
    uint8_t axes_mask; /* bits 0/1/2 = X/Y/Z exceeded threshold */
} eg_motion_event_t;

static inline esp_err_t eg_motion_delta(const eg_peripheral_reading_t *previous,
    const eg_peripheral_reading_t *current,uint16_t threshold_mg,eg_motion_event_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_motion_event_t){0};
    if(!previous || !current || !threshold_mg || threshold_mg>16000 ||
       !previous->valid || !current->valid || !previous->vector || !current->vector ||
       previous->kind!=EG_MEASURE_ACCEL_MG || current->kind!=EG_MEASURE_ACCEL_MG ||
       current->sampled_us<=previous->sampled_us ||
       current->sampled_us-previous->sampled_us>UINT64_C(1000000))return ESP_ERR_INVALID_ARG;
    for(unsigned i=0;i<3;++i)if(previous->axes[i]<-16000 || previous->axes[i]>16000 ||
        current->axes[i]<-16000 || current->axes[i]>16000)return ESP_ERR_INVALID_RESPONSE;
    out->sampled_us=current->sampled_us;
    for(unsigned i=0;i<3;++i){
        int32_t d=current->axes[i]-previous->axes[i];
        uint32_t a=(uint32_t)(d<0?-d:d);
        if(a>out->peak_delta_mg)out->peak_delta_mg=a;
        if(a>=threshold_mg)out->axes_mask|=(uint8_t)(1u<<i);
    }
    return ESP_OK;
}
