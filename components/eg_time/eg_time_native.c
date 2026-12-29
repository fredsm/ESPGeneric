#include "eg_time.h"
#include <sys/time.h>
esp_err_t eg_time_native_set(uint64_t epoch)
{
    if(epoch<EG_TIME_MIN_US||epoch>=EG_TIME_END_US)return ESP_ERR_INVALID_ARG;
    struct timeval v={.tv_sec=(time_t)(epoch/1000000),.tv_usec=(suseconds_t)(epoch%1000000)};
    if((uint64_t)v.tv_sec!=epoch/1000000)return ESP_ERR_NOT_SUPPORTED;
    return settimeofday(&v,NULL)==0?ESP_OK:ESP_FAIL;
}
esp_err_t eg_time_native_get(uint64_t *epoch)
{
    if(!epoch)return ESP_ERR_INVALID_ARG;
    *epoch=0;struct timeval v;
    if(gettimeofday(&v,NULL)!=0||v.tv_sec<0||v.tv_usec<0||v.tv_usec>=1000000)return ESP_FAIL;
    if((uint64_t)v.tv_sec>=EG_TIME_END_US/1000000)return ESP_ERR_INVALID_RESPONSE;
    *epoch=(uint64_t)v.tv_sec*1000000+(uint64_t)v.tv_usec;
    return ESP_OK;
}
