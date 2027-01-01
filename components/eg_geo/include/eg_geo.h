#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef bool (*geo_read_t)(void *,uint64_t,void *,size_t);
typedef struct {
    uint8_t *pixels;
    unsigned side,x,y,z,min_zoom,max_zoom;
    uint8_t type;
} geo_tile_t;
typedef struct {
    geo_tile_t tile;
    size_t limit,used,peak;
    unsigned denied,loads,errors;
} geo_cache_t;
/* Single foreground owner. A failed lookup leaves the prior tile untouched. */
bool eg_geo_load(geo_cache_t *,geo_read_t,void *,uint64_t size,bool archive,unsigned z,unsigned x,unsigned y);
void eg_geo_clear(geo_cache_t *);
bool eg_geo_prediction(const uint8_t *,size_t,unsigned year,unsigned month,unsigned day);
bool eg_geo_database(const uint8_t *,size_t,uint32_t identity,uint32_t saved,uint32_t now,uint32_t receiver);
bool eg_geo_ack(const uint8_t *,size_t,const uint8_t *,size_t);
#ifdef __cplusplus
}
#endif
