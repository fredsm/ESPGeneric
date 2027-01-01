#include "eg_scanout.h"
#ifdef EG_LIMIT_SCANOUT_MAX
#include "eg_resource_budget.h"
#include "eg_pressure.h"
#endif
#include "esp_heap_caps.h"
#include "esp_cache.h"
#include <string.h>

esp_err_t eg_scanout_plan(const eg_board_scanout_t *t,bool dsi,uint8_t psram_mb,size_t *bytes)
{
    if (!bytes) return ESP_ERR_INVALID_ARG;
    *bytes=0;
    if (!t || !t->width || !t->height || (t->width&3u) ||
        t->width>(dsi?1920:1024) || t->height>(dsi?1200:1024) ||
        t->pclk_hz<1000000 || t->pclk_hz>(dsi?80000000u:40000000u) ||
        (dsi && (t->pclk_hz<10000000u || t->pclk_hz%1000000u || 240000000u%t->pclk_hz)) ||
        !t->hsync_pulse || t->hsync_pulse>64 || !t->vsync_pulse || t->vsync_pulse>64 ||
        !t->hsync_back || t->hsync_back>255 || !t->hsync_front || t->hsync_front>255 ||
        !t->vsync_back || t->vsync_back>255 || !t->vsync_front || t->vsync_front>255 ||
        (unsigned)t->width+t->hsync_pulse+t->hsync_back+t->hsync_front>2048 ||
        (unsigned)t->height+t->vsync_pulse+t->vsync_back+t->vsync_front>(dsi?1536u:1024u) ||
        (!dsi && (unsigned)t->vsync_pulse+t->vsync_back>256u) ||
        !t->framebuffer_limit_bytes || t->framebuffer_limit_bytes>4u*1024u*1024u)
        return ESP_ERR_INVALID_ARG;
    size_t n=(size_t)t->width*t->height*2u;
    if(n>t->framebuffer_limit_bytes) return ESP_ERR_INVALID_SIZE;
    if((size_t)psram_mb*1024u*1024u<n+EG_SCANOUT_PSRAM_RESERVE) return ESP_ERR_NO_MEM;
    *bytes=n;
    return ESP_OK;
}
esp_err_t eg_scanout_admit(size_t bytes)
{
    if(!bytes || bytes>4u*1024u*1024u) return ESP_ERR_INVALID_SIZE;
    multi_heap_info_t heap={0};
    heap_caps_get_info(&heap,MALLOC_CAP_SPIRAM|MALLOC_CAP_DMA|MALLOC_CAP_8BIT);
#ifdef EG_LIMIT_SCANOUT_MAX
    /* The LCD driver owns one indivisible DMA frame. Optional rendering
     * scratch may shrink independently, never the active pixel geometry. */
    const uint64_t reserve=EG_SCANOUT_PROTECTED>EG_SCANOUT_PSRAM_RESERVE ?
                           EG_SCANOUT_PROTECTED:EG_SCANOUT_PSRAM_RESERVE;

    const eg_budget_rule_t rule={.minimum=EG_LIMIT_SCANOUT_MIN,.maximum=EG_LIMIT_SCANOUT_MAX,
                                 .preferred_percent=EG_LIMIT_SCANOUT_PCT};
    eg_resource_bounds_t bounds;
    if(heap.total_free_bytes<reserve ||
       eg_budget_bounds(&rule,EG_RESOURCE_BYTES,heap.total_free_bytes-reserve,bytes,1,&bounds)
       !=EG_GRANT_OK || bounds.minimum>heap.total_free_bytes-reserve ||
       bounds.minimum>heap.largest_free_block){
        eg_work_refused(EG_REFUSE_SCANOUT);
        return ESP_ERR_NO_MEM;
    }
#endif
    return heap.largest_free_block>=bytes && heap.total_free_bytes>=bytes+EG_SCANOUT_PSRAM_RESERVE
        ? ESP_OK:ESP_ERR_NO_MEM;
}
esp_err_t eg_scanout_claim(eg_resources_t *r,uint8_t owner,const eg_resource_key_t *keys,size_t n)
{
    if(!r || !keys || !n || n>EG_RESOURCE_LIMIT || owner>=EG_RESOURCE_OWNER_LIMIT)
        return ESP_ERR_INVALID_ARG;
    for(size_t i=0;i<n;i++) if(eg_resources_owner(r,keys[i])!=EG_RESOURCE_NO_OWNER)
        return ESP_ERR_INVALID_STATE;
    return eg_resources_claim(r,owner,keys,n)?ESP_OK:ESP_ERR_INVALID_STATE;
}
esp_err_t eg_scanout_write(const eg_board_scanout_t *t,void *frame,size_t frame_bytes,
                           const eg_display_region_t *r,const void *pixels,size_t bytes)
{
    if(!t || !frame || !pixels || !r || !r->width || !r->height ||
        r->x>=t->width || r->y>=t->height || r->width>t->width-r->x ||
        r->height>t->height-r->y || !t->width || !t->height)
        return ESP_ERR_INVALID_ARG;
    size_t stride=(size_t)t->width*2u, row=(size_t)r->width*2u;
    if(stride>SIZE_MAX/t->height || row>SIZE_MAX/r->height ||
        frame_bytes!=stride*t->height || frame_bytes>t->framebuffer_limit_bytes ||
        frame_bytes>4u*1024u*1024u || bytes!=row*r->height)
        return ESP_ERR_INVALID_SIZE;
    uint8_t *dst=(uint8_t *)frame+(size_t)r->y*stride;
    const uint8_t *src=pixels;
    /* Reject overlap (also protects the native buffer from an accidental
     * alias); no pointer is held by the DMA engine except its own frame. */
    uintptr_t a=(uintptr_t)frame,b=(uintptr_t)pixels;
    if((b>=a && b-a<frame_bytes)||(a>=b && a-b<bytes)) return ESP_ERR_INVALID_ARG;
    for(unsigned y=0;y<r->height;y++)
        memcpy(dst+(size_t)y*stride+(size_t)r->x*2u,src+(size_t)y*row,row);
    return esp_cache_msync(dst,stride*r->height,ESP_CACHE_MSYNC_FLAG_DIR_C2M|ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}
