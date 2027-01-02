#include "eg_geo.h"
#include <stdlib.h>
#include "eg_memory.h"
enum { GP_ARCHIVE=145, GP_FOLDER, GP_SPLIT, GP_LAYERS, GP_TILE_OFF, GP_WPT_OUT, GP_WPT_IN,
       GP_AID, GP_BACKUP, GP_RESTORE, GP_CANCEL_AID, GP_TRIP, GP_UNITS, GP_REMIND,
       GP_MAP_ENABLE, GP_LOG_ENABLE, GP_REMOVE_MAP, GP_SYNC, GP_INSTALL_MAP };
typedef struct {
    geo_cache_t cache,nearby[8];
    unsigned scan;
    size_t reserved,grant,high;
    eg_inspector_t *owner;
    unsigned min_zoom,max_zoom,provider,volume,generation,trip,aid,install_rev,install_volume;
    int left,top;
    bool visible,overlay,miles,no_reminder,no_map,no_log;
    char attribution[24];
    uint64_t retry,deadline;
} geo_state_t;
static geo_state_t geo={.overlay=true};
static const char *const providers[]={"Grid","PMTiles","PNG folder","Split PMTiles"};
static const char *const trips[]={"User/track.egt","User/trip2.egt","User/trip3.egt","User/trip4.egt"};
static const char *const exports[]={"User/track.gpx","User/trip2.gpx","User/trip3.gpx","User/trip4.gpx"};
static void geo_neighbors_clear(void)
{
    for(unsigned i=0;i<8;i++)eg_geo_clear(&geo.nearby[i]);
    geo.scan=0;eg_gps.tiles=0;
}
static void geo_release(void)
{
    geo_neighbors_clear();
    eg_geo_clear(&geo.cache);
    geo.visible=false;
}
static void geo_deactivate(void)
{
    geo_release();geo.provider=0;geo.attribution[0]=0;
}
static double mercator(int32_t lat);
static gps_point_t map_center(void)
{
#ifdef EG_STUDIO_SHELL
    extern gps_point_t eg_panel_hint;
    if(eg_panel_hint.flags==GPS_MANUAL_POINT)return eg_panel_hint;
#endif
    eg_gps_t *g=&eg_gps;
    if(g->fresh)return eg_gps_point();
    if(g->count)return g->track[g->cursor];
    if(g->last.utc.year)return g->last;
    if(eg_gps_place_valid(&g->places[g->index].point))return g->places[g->index].point;
    if(g->car.utc.year)return g->car;
    if(g->pack_count)return (gps_point_t){.lat=g->pack[0].lat,.lon=g->pack[0].lon};
    return (gps_point_t){0};
}
