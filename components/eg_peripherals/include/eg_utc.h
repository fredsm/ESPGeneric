#pragma once
#include <stdbool.h>
#include <stdint.h>
/* UTC calendar shared by RTC and GNSS. No timezone, clock setter or epoch
 * inference. This first version deliberately accepts 2000-2099 only. */
typedef struct {
    uint16_t year, millisecond;
    uint8_t month,day,hour,minute,second;
} eg_utc_t;
static inline bool eg_utc_valid(const eg_utc_t *t)
{
    if(!t || t->year<2000 || t->year>2099 || t->month<1 || t->month>12 ||
       t->day<1 || t->hour>23 || t->minute>59 || t->second>59 || t->millisecond>999)return false;
    unsigned days=t->month==2?28u+(t->year%4==0):
        (t->month==4||t->month==6||t->month==9||t->month==11)?30u:31u;
    return t->day<=days;
}
