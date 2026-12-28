#include "eg_reference_tools.h"
#include "eg_memory.h"
static esp_err_t uptime(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)a;(void)n;
    uint64_t seconds=now/UINT64_C(1000000);
    next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_U32,.value=seconds>UINT32_MAX?UINT32_MAX:(uint32_t)seconds};
    next->complete=true;return ESP_OK;
}
static esp_err_t heap(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)now;(void)a;(void)n;
    eg_memory_info_t memory;
    eg_memory_snapshot(&memory);
    uint64_t bytes=memory.internal.free;
    next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_U32,.value=bytes>UINT32_MAX?UINT32_MAX:(uint32_t)bytes};
    next->complete=true;return ESP_OK;
}
static esp_err_t wait(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)n;
    uint64_t ms=a[0].value.number;
    if(ms<1 || ms>60000 || now>=EG_TOOL_NO_DEADLINE-ms*1000u)return ESP_ERR_INVALID_ARG;
    next->due_us=now+ms*1000u;return ESP_OK;
}
static esp_err_t complete(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)now;
    next->complete=true;next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_BOOL,.value=1};return ESP_OK;
}
static esp_err_t stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{(void)ctx;(void)owner;(void)reason;return ESP_OK;}
static const eg_tool_ops_t uptime_ops={.start=uptime,.step=complete,.stop=stop};
static const eg_tool_ops_t heap_ops={.start=heap,.step=complete,.stop=stop};
static const eg_tool_ops_t wait_ops={.start=wait,.step=complete,.stop=stop,.argument_types={EG_TOOL_VALUE_U32}};
static const eg_tool_descriptor_t catalog[]={
    {.id=EG_REF_UPTIME,.name="Uptime seconds",.category=EG_TOOL_SYSTEM,.ops=&uptime_ops},
    {.id=EG_REF_FREE_HEAP,.name="Free heap bytes",.category=EG_TOOL_SYSTEM,.ops=&heap_ops},
    {.id=EG_REF_WAIT,.name="Wait milliseconds",.category=EG_TOOL_UTILITIES,.flags=EG_TOOL_BACKGROUND,.ops=&wait_ops},
};
static const uint16_t diagnostics[]={EG_REF_UPTIME,EG_REF_FREE_HEAP},utilities[]={EG_REF_WAIT};
static const eg_addon_descriptor_t addons[]={
    {.id=0,.name="Diagnostics",.tools=diagnostics,.count=2},
    {.id=1,.name="Utilities",.tools=utilities,.count=1}
};
const eg_tool_descriptor_t *eg_reference_tools(size_t *count)
{if(count)*count=sizeof(catalog)/sizeof(catalog[0]);return catalog;}
const eg_addon_descriptor_t *eg_reference_addons(size_t *count)
{if(count)*count=sizeof(addons)/sizeof(addons[0]);return addons;}
