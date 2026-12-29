#include "eg_system_info.h"
#include "eg_system.h"
#include "eg_board.h"
#include "eg_platform.h"
#include "eg_memory.h"
#include <string.h>
static void put(uint8_t *b,uint64_t v,unsigned n)
{for(unsigned i=0;i<n;++i)b[i]=(uint8_t)(v>>(8*i));}
esp_err_t eg_system_identity(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    (void)ctx;
    if(!out||!req||n!=1||req[0]>6)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    const eg_system_info_t *s=eg_system_info();
    const eg_board_info_t *b=eg_board_info();
    const eg_platform_info_t *p=eg_platform_info();
    const char *fields[]={s->project,s->version,s->sdk,b->id,b->variant,b->target,p->architecture};
    const char *text=fields[req[0]];
    if(!text)return ESP_ERR_INVALID_STATE;
    size_t len=0;
    while(len<EG_MANAGEMENT_BYTES&&text[len])++len;
    if(len==EG_MANAGEMENT_BYTES)return ESP_ERR_INVALID_SIZE;
    memcpy(out->bytes,text,len);out->length=(uint8_t)len;
    return ESP_OK;
}
esp_err_t eg_system_health(void *ctx,const uint8_t *req,size_t n,eg_management_value_t *out)
{
    (void)ctx;(void)req;
    if(!out||n)return ESP_ERR_INVALID_ARG;
    *out=(eg_management_value_t){0};
    eg_memory_info_t m;eg_memory_snapshot(&m);
    const size_t values[]={m.internal.total,m.internal.free,m.internal.minimum_free,m.internal.largest_free,
        m.psram.total,m.psram.free,m.psram.minimum_free,m.psram.largest_free};
#if SIZE_MAX > UINT32_MAX
    for(unsigned i=0;i<8;++i)if(values[i]>UINT32_MAX)return ESP_ERR_INVALID_SIZE;
#endif
    const eg_board_info_t *b=eg_board_info();
    put(out->bytes,eg_system_uptime_us(),8);put(out->bytes+8,eg_system_info()->reset_reason,4);
    out->bytes[12]=b->configured_flash_mb;out->bytes[13]=b->configured_psram_mb;
    out->bytes[14]=b->routing_verified;out->bytes[15]=b->native_radio;
    for(unsigned i=0;i<8;++i)put(out->bytes+16+4*i,values[i],4);
    out->length=48;return ESP_OK;
}
