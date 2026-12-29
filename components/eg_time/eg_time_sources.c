#include "eg_features_generated.h"
#include "eg_system.h"
#if defined(EG_BUILD_HAS_RTC_DS3231)
#include "eg_time_rtc.h"
#endif
#if defined(EG_BUILD_HAS_GNSS_NMEA)
#include "eg_time_gnss.h"
#endif
static bool calendar(const eg_utc_t *t,uint64_t *out)
{
    if(!eg_utc_valid(t))return false;
    const uint16_t days_before_month[]={0,31,59,90,120,151,181,212,243,273,304,334};
    uint32_t y=t->year-2000;
    uint32_t days=365*y+(y+3)/4+days_before_month[t->month-1]+(t->month>2&&t->year%4==0)+t->day-1;
    *out=EG_TIME_MIN_US+((uint64_t)days*86400+t->hour*3600u+t->minute*60u+t->second)*1000000+t->millisecond*1000u;
    return true;
}
#ifdef EG_BUILD_HAS_RTC_DS3231
esp_err_t eg_time_rtc_observe(eg_ds3231_t *rtc,eg_time_sample_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_time_sample_t){0};
    eg_utc_t utc;esp_err_t e=eg_ds3231_read(rtc,&utc);if(e)return e;
    uint64_t now=eg_system_uptime_us(),epoch;
    if(!calendar(&utc,&epoch))return ESP_ERR_INVALID_RESPONSE;
    *out=(eg_time_sample_t){.epoch_us=epoch,.sampled_us=now,.source=EG_TIME_RTC};return ESP_OK;
}
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
esp_err_t eg_time_gnss_observe(const eg_gnss_t *gnss,eg_time_sample_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_time_sample_t){0};
    eg_gnss_fix_t fix;uint64_t now=eg_system_uptime_us();
    esp_err_t e=eg_gnss_snapshot(gnss,now,&fix);if(e)return e;
    uint64_t epoch;if(!fix.valid||fix.sampled_us>now||now-fix.sampled_us>EG_TIME_SAMPLE_MAX_AGE_US||
        !calendar(&fix.utc,&epoch))return ESP_ERR_INVALID_RESPONSE;
    *out=(eg_time_sample_t){.epoch_us=epoch,.sampled_us=fix.sampled_us,.source=EG_TIME_GNSS};return ESP_OK;
}
#endif
