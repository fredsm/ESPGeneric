#include "eg_time.h"
#include "eg_system.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_time_t)<=24,"time service budget");
#endif
static bool in_range(uint64_t time){return time>=EG_TIME_MIN_US&&time<EG_TIME_END_US;}
esp_err_t eg_time_init(eg_time_t *t)
{
    if(!t)return ESP_ERR_INVALID_ARG;
    if(t->initialized)return ESP_ERR_INVALID_STATE;
    *t=(eg_time_t){.initialized=true};return ESP_OK;
}
void eg_time_shutdown(eg_time_t *t){if(t)*t=(eg_time_t){0};}
esp_err_t eg_time_accept(eg_time_t *t,const eg_time_sample_t *s,uint64_t now)
{
    if(!t||!s)return ESP_ERR_INVALID_ARG;
    if(!t->initialized)return ESP_ERR_INVALID_STATE;
    if(s->source<EG_TIME_MANUAL||s->source>EG_TIME_SNTP||!in_range(s->epoch_us)||
       s->sampled_us>now||now-s->sampled_us>EG_TIME_SAMPLE_MAX_AGE_US||
       (s->source==EG_TIME_MANUAL&&s->sampled_us!=now)||
       (t->valid&&now<t->synced_us))return ESP_ERR_INVALID_ARG;
    uint64_t adjusted=s->epoch_us+(now-s->sampled_us);
    if(!in_range(adjusted))return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_time_native_set(adjusted);
    if(e){t->valid=false;return e;} /* a failed setter cannot establish provenance */
    *t=(eg_time_t){.epoch_us=adjusted,.synced_us=now,.source=s->source,.initialized=true,.valid=true};
    return ESP_OK;
}
esp_err_t eg_time_status(const eg_time_t *t,uint64_t now,eg_time_status_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_time_status_t){0};
    if(!t||!t->initialized)return ESP_ERR_INVALID_STATE;
    if(!t->valid||now<t->synced_us)return ESP_OK;
    uint64_t age=now-t->synced_us,native=0;
    if(age>=EG_TIME_END_US-t->epoch_us)return ESP_OK;
    esp_err_t e=eg_time_native_get(&native);if(e)return e;
    uint64_t expected=t->epoch_us+age;
    if(!in_range(native)||(native>expected?native-expected:expected-native)>EG_TIME_SAMPLE_MAX_AGE_US)
        return ESP_OK; /* external clock jump or drift beyond provenance tolerance */
    *out=(eg_time_status_t){.epoch_us=native,.age_us=age,.source=t->source,.valid=true};return ESP_OK;
}
static void put64(uint8_t *b,uint64_t v){for(unsigned i=0;i<8;++i)b[i]=(uint8_t)(v>>(8*i));}
esp_err_t eg_time_management_status(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    (void)req;if(!out||n)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    eg_time_status_t status;esp_err_t e=eg_time_status(ctx,eg_system_uptime_us(),&status);if(e)return e;
    put64(out->bytes,status.epoch_us);put64(out->bytes+8,status.age_us);
    out->bytes[16]=status.source;out->bytes[17]=status.valid;out->length=18;return ESP_OK;
}
esp_err_t eg_time_management_set(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    if(!req||n!=8||!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    uint64_t epoch=0,now=eg_system_uptime_us();
    for(unsigned i=0;i<8;++i)epoch|=(uint64_t)req[i]<<(8*i);
    const eg_time_sample_t sample={.epoch_us=epoch,.sampled_us=now,.source=EG_TIME_MANUAL};
    return eg_time_accept(ctx,&sample,now);
}
