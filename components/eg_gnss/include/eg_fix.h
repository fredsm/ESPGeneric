#pragma once
#include "eg_utc.h"
#define EG_GNSS_LINE_BYTES 96u
#define EG_GNSS_POLL_MAX_GAP_US UINT64_C(250000)
#define EG_GNSS_MAX_AGE_US UINT64_C(2000000)
enum { EG_GNSS_SPEED=1, EG_GNSS_HEADING=2, EG_GNSS_ALTITUDE=4, EG_GNSS_SATELLITES=8 };
/* A coherent RMC position/time plus optional matching GGA metadata.
 * sampled_us is monotonic receipt time, NOT time of satellite measurement.
 * Zero is valid when the corresponding availability flag is present. */
typedef struct {
    uint64_t sampled_us;
    eg_utc_t utc;
    int32_t latitude_e7,longitude_e7,altitude_mm,speed_mmps,heading_mdeg;
    uint8_t available,satellites,quality;
    bool valid;
} eg_gnss_fix_t;
typedef struct {
    uint64_t received_us;
    uint32_t time_ms;
    int32_t latitude_e7,longitude_e7,altitude_mm;
    uint8_t satellites,quality,available;
    bool valid;
} eg_gnss_gga_t;
