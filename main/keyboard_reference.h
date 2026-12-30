#pragma once
#include <stddef.h>
#include <stdint.h>

/* Reference caller only: zero denotes invalid input. Bounded digits,
 * no atoi/locale/overflow and no changes to the Wait tool contract. */
static inline uint32_t eg_reference_wait_value(const char *text,size_t length)
{
    if(!text||!length||length>5)return 0;
    uint32_t value=0;
    for(size_t i=0;i<length;i++){
        if(text[i]<'0'||text[i]>'9')return 0;
        value=value*10u+(uint32_t)(text[i]-'0');
    }
    return value<=60000u?value:0;
}
