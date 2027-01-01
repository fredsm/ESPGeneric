/* Callisto gps_navigation_screen, car_finder and track_logger workflows.
 * Reuse the shell's page navigation on all display sizes. */
#include <math.h>
enum { GPS_HOME=22,GPS_DETAILS,GPS_MAP_VIEW,GPS_PACKS,GPS_POINTS,GPS_TRACK,GPS_CAR,
       GPS_HISTORY,GPS_ASSIST,GPS_SOURCE,GPS_PLAY,GPS_SKY };
enum { GP_TOGGLE=80,GP_DETAILS,GP_MAP,GP_PACKS,GP_POINTS,GP_TRACK,GP_CAR,GP_HISTORY,
       GP_ASSIST,GP_SOURCE,GP_PLAY,GP_SKY,GP_SCENE,GP_SAVE,GP_CLEAR,GP_FIND,GP_NEXT,
       GP_START,GP_PAUSE,GP_STOP,GP_INTERVAL,GP_EXPORT,GP_DISK,GP_RETAIN,GP_STEP,
       GP_REWIND,GP_RUN,GP_ZOOM,GP_EAST,GP_WEST,GP_CENTER,GP_CANVAS,GP_LOAD,GP_UNLOAD,
       GP_RECOVER,GP_NEW,GP_NORTH,GP_SOUTH,GP_NAME,GP_FASTER,GP_BACK,GP_MODE,GP_IMPORT,GP_GUIDE,
       GP_COORD,GP_SEARCH,GP_GROUP,GP_SAME_GROUP,GP_ROUTE_MODE };
static const char *const group_names[GPS_GROUPS]={"General","Home","Work","Travel"};
static const char *const scenes[]={"Cold start","Stationary","Driving","Tunnel","Disconnected","Bad checksum"};
static const char *fix_label(void)
{
    if(!eg_gps.power)return "Unavailable";
    if(!eg_gps.clients)return "Off";
    if(eg_gps_qualified())return "Fixed";
    if(eg_gps.fresh)return "Weak";
    return eg_gps.first?"Stale":"Searching";
}
static void gps_coord(char *out,size_t cap,int32_t value)
{
    unsigned n=value<0?(unsigned)-(int64_t)value:(unsigned)value;
    snprintf(out,cap,"%s%u.%07u",value<0?"-":"",n/10000000,n%10000000);
}
static void gps_position(menu_t *menu,gps_point_t p)
{
    char value[20];
    gps_coord(value,sizeof(value),p.lat);row(menu,0,SH_CARD,"Lat %s",value);
    gps_coord(value,sizeof(value),p.lon);row(menu,0,SH_CARD,"Lon %s",value);
    if(p.flags==GPS_MANUAL_POINT){row(menu,0,SH_DIM,"Manual position");return;}
    row(menu,0,SH_DIM,"%02u:%02u:%02u UTC",p.utc.hour,p.utc.minute,p.utc.second);
}
static void guidance(menu_t *menu,gps_point_t destination)
{
    if(!eg_gps_qualified()){row(menu,0,SH_DIM,"Waiting for fix");return;}
    double bearing;
    unsigned distance=(unsigned)eg_gps_distance(eg_gps_point(),destination,&bearing);
    row(menu,0,SH_TEAL,distance<=5?"Within 5 m":"Direct %u m",distance);
    if(distance>5)row(menu,0,SH_BLUE,"Bearing %03u deg",(unsigned)bearing);
}
static void gps_rows(menu_t *menu)
{
    eg_gps_t *g=&eg_gps;gps_stream_t *r=&g->stream;
    eg_shell_t *s=menu->s;
    unsigned v=MAN(s)->view;
    bool recording=(g->clients&GPS_LOG)!=0;
#define G(...) row(menu,__VA_ARGS__)
    switch(v){
    case GPS_HOME:
        G(GP_TOGGLE,g->clients?SH_TEAL:SH_BLUE,"%s  %s",fix_label(),g->clients?"Stop":"Start");
        if(g->fresh)G(0,SH_CARD,"%u km/h   %u sat",(unsigned)(g->live.speed_mmps*36u/10000),g->live.satellites);
        G(GP_DETAILS,SH_CARD,"Satellite details");
        G(GP_MAP,SH_BLUE,"Maps");
        G(GP_POINTS,SH_CARD,"Waypoints");
        G(GP_TRACK,recording?SH_TEAL:SH_CARD,recording?"Recording %u pts":"Track Logger",g->count);
        G(GP_CAR,SH_CARD,"Car Finder");
        if(g->simulated)G(GP_SCENE,SH_BLUE,"Sim: %s",scenes[g->scenario]);
        if(g->fresh){
            G(0,SH_BLUE,g->external?"External JSON":"NMEA");
            gps_position(menu,eg_gps_point());
            G(0,SH_DIM,"Age %u ms",(unsigned)((s->now-g->live.sampled_us)/1000));
            if(g->live.available&EG_GNSS_SPEED)G(0,SH_CARD,"%u km/h",(unsigned)(g->live.speed_mmps*36u/10000));
            if((g->live.available&EG_GNSS_HEADING) && g->live.speed_mmps>500)
                G(0,SH_CARD,"Course %u deg",(unsigned)(g->live.heading_mdeg/1000));
            if(g->live.available&EG_GNSS_ALTITUDE)G(0,SH_CARD,"Altitude %d m",(int)(g->live.altitude_mm/1000));
        }
        G(GP_PACKS,SH_CARD,"Map Packages");G(GP_HISTORY,SH_CARD,"History");
        G(GP_ASSIST,SH_CARD,"Assistance");G(GP_SOURCE,SH_CARD,"Receiver settings");
        break;
    case GPS_DETAILS:
        G(GP_SKY,SH_TEAL,"Satellite sky");
        G(0,SH_CARD,"Used %u Visible %u",r->used,r->visible);
        if(r->hdop)G(0,SH_CARD,"HDOP %u.%02u",r->hdop/100,r->hdop%100);
        if(r->sigma)G(0,SH_CARD,"Sigma %u.%02u m",r->sigma/100,r->sigma%100);
        if(g->first)G(0,SH_BLUE,"First fix %u ms",(unsigned)((g->first-g->start)/1000));
        G(0,SH_DIM,"Good %u Bad %u",r->good,r->bad);
        G(0,SH_DIM,"Poll gaps %u",g->gaps);
        for(unsigned i=0;i<r->count;i++)
            G(0,r->sky[i].signal>=35?SH_TEAL:SH_CARD,"SV %02u  %u dB-Hz",r->sky[i].id,r->sky[i].signal);
        break;
    case GPS_MAP_VIEW:case GPS_SKY:{
        unsigned rows=menu->rows;
        if(!s->page){
            int footer=s->h>100?menu->bar/2:0;
            cell(s,menu->g,menu->bar,s->w-menu->g*2,menu->h*rows-menu->g-footer,GP_CANVAS,SH_BLUE,
                v==GPS_SKY?"Sky / next":"Map / next");
            s->dirty|=BIT(s->count-1);
            if(footer){
                char label[26];
                if(v==GPS_SKY)snprintf(label,sizeof(label),"N up / %u visible",r->visible);
                else snprintf(label,sizeof(label),"Z%u / %.16s",g->zoom,g->pack_count?g->credit:"Grid only");
                cell(s,menu->g,menu->bar+menu->h*rows-menu->g-footer,s->w-2*menu->g,footer,GP_CANVAS+20,SH_DIM,label);
            }
        }
        menu->count=rows;
        if(v==GPS_SKY){
            G(0,SH_BLUE,"North up");
            for(unsigned i=0;i<r->count;i++)
                G(0,SH_CARD,"SV%u Az%u El%u",r->sky[i].id,r->sky[i].azimuth,r->sky[i].elevation);
            break;
        }
        G(GP_ZOOM,SH_TEAL,"Zoom %u",g->zoom);
        G(GP_CENTER,SH_BLUE,"Recenter");
        G(GP_EAST,SH_CARD,"East");G(GP_WEST,SH_CARD,"West");
        G(GP_NORTH,SH_CARD,"North");G(GP_SOUTH,SH_CARD,"South");
        G(GP_PACKS,SH_BLUE,"Map Packages");G(GP_POINTS,SH_CARD,"Waypoints");
        G(GP_FIND,SH_TEAL,g->clients&GPS_MAP?"Stop following":"Follow GPS");
        G(0,SH_DIM,g->pack_count?"Local vector map":"Coordinate grid");
        if(g->pack_count)G(0,SH_DIM,"%s",g->credit);
        break;}
    case GPS_PACKS:
        G(GP_DISK,SH_BLUE,g->volume?"SD card":"Internal");
        G(0,SH_DIM,"User/map.egm");
        G(GP_LOAD,SH_TEAL,"Load vector pack");
        G(0,SH_CARD,"%u vertices",g->pack_count);
        if(g->pack_count){G(0,SH_DIM,"%s",g->credit);G(GP_UNLOAD,SH_DANGER,"Deactivate");}
        break;
    case GPS_POINTS:case GPS_CAR:{
        bool car=v==GPS_CAR;
        gps_point_t point=car?g->car:g->places[g->index].point;
        if(!car)G(GP_NEXT,SH_BLUE,"Place %u / %u",g->index+1,GPS_PLACES);
        if(!car && g->places[g->index].name[0])G(GP_NAME,SH_BLUE,"%s",g->places[g->index].name);
        G(GP_SAVE,SH_TEAL,car?"Save parking":"Save current fix");
        if(!car){
            G(GP_COORD,SH_BLUE,"Enter lat,lon");
            G(GP_SEARCH,SH_CARD,"Search by name");
            if(eg_gps_place_valid(&point)){
                G(GP_GROUP,SH_BLUE,"Group: %s",group_names[g->group[g->index]]);
                G(GP_SAME_GROUP,SH_CARD,"Next in group");
            }
        }
        if(eg_gps_place_valid(&point)){
            G(GP_FIND,SH_BLUE,g->following?"End guidance":car?"Find car":"Navigate");
            if(g->following)guidance(menu,point);
            gps_position(menu,point);
            G(GP_CLEAR,SH_DANGER,"Clear saved position");
        }
        break;}
    case GPS_TRACK:
        if(recording){
            G(GP_STOP,SH_DANGER,"Stop and save");G(GP_PAUSE,SH_BLUE,g->paused?"Resume":"Pause");
            if(g->reminder)G(0,SH_CARD,"Stationary 15 min");
        }else{
            if(!g->count)G(GP_START,SH_TEAL,"Start recording");
            else{G(GP_PLAY,SH_TEAL,"Playback");G(GP_NEW,SH_DANGER,"Clear session");}
            G(GP_INTERVAL,SH_CARD,"Interval %u s",g->interval);
            G(GP_DISK,SH_BLUE,g->volume?"SD card":"Internal");
            if(g->count)G(GP_EXPORT,SH_CARD,"Export track.gpx");
            else{G(GP_RECOVER,SH_CARD,"Recover track");G(GP_IMPORT,SH_CARD,"Import track.gpx");}
        }
        G(0,SH_CARD,"%u / %u points",g->count,GPS_MAX_POINTS);
        if(g->count>1){
            double length=0;
            for(unsigned i=1;i<g->count;i++)if(!(g->track[i].flags&128))
                length+=eg_gps_distance(g->track[i-1],g->track[i],NULL);
            G(0,SH_BLUE,"Distance %u m",(unsigned)length);
            G(0,SH_CARD,"Elapsed %llu s",(unsigned long long)(eg_gps_elapsed(g->track,g->track+g->count-1)/1000000));
        }
        G(0,SH_DIM,"%s",fix_label());
        break;
    case GPS_PLAY:
        if(g->clients&GPS_NAV){
            G(GP_GUIDE,SH_TEAL,"End route guidance");
            if(!g->route)guidance(menu,g->track[g->cursor]);
            else{
                gps_progress_t progress;
                if(!eg_gps_qualified())G(0,SH_DIM,"Waiting for fix");
                else if(!eg_gps_progress(g->track,g->count,eg_gps_point(),g->route==2,&progress))
                    G(0,SH_DIM,"No route segment");
                else{
                    bool arrived=progress.remaining<=5 && progress.offset<=5;
                    if(arrived)G(0,SH_TEAL,"Segment complete");
                    else if(progress.offset>30)G(0,SH_DANGER,"Off route %u m",(unsigned)progress.offset);
                    else G(0,SH_TEAL,"On route");
                    G(0,SH_BLUE,"Remaining %u m",(unsigned)progress.remaining);
                    G(0,SH_CARD,"Along %u m",(unsigned)progress.along);
                    if(!arrived)G(0,SH_CARD,"Bearing %03u deg",(unsigned)progress.bearing);
                }
            }
        }else G(GP_GUIDE,SH_BLUE,g->route?"Follow track":"Guide to point");
        if(g->count>1)G(GP_ROUTE_MODE,SH_CARD,"Mode: %s",g->route==2?"Reverse":g->route?"Forward":"Point");
        G(GP_RUN,SH_TEAL,g->playing?"Pause playback":"Play");
        G(GP_STEP,SH_BLUE,"Next %u / %u",g->cursor+1,g->count);
        G(GP_BACK,SH_CARD,"Previous");G(GP_REWIND,SH_CARD,"Rewind");
        G(GP_FASTER,SH_CARD,"Playback %ux",1u<<g->speed);
        if(g->count)gps_position(menu,g->track[g->cursor]);
        G(GP_MAP,SH_BLUE,"View track");break;
    case GPS_HISTORY:
        G(GP_RETAIN,SH_BLUE,g->history?"Remember: on":"Remember: off");
        if(eg_gps_point_valid(&g->last)){
            G(0,SH_DIM,"Last known only");gps_position(menu,g->last);
            G(0,SH_CARD,"%04u-%02u-%02u",g->last.utc.year,g->last.utc.month,g->last.utc.day);
            G(0,SH_DIM,"%s",g->source==2?"External":g->source==1?"NMEA":"Source unknown");G(GP_CLEAR,SH_DANGER,"Forget position");
        }else G(0,SH_DIM,"No stored position");
        break;
    case GPS_ASSIST:
        G(0,SH_BLUE,"Passive NMEA");
        G(0,SH_CARD,"TX unsupported");
        G(0,SH_DIM,"No aid commands");
        if(g->last.utc.year)G(0,SH_DIM,"Cached position");
        break;
    case GPS_SOURCE:
        G(0,SH_BLUE,"%s",g->device?g->device:"No receiver");
        G(0,SH_CARD,"Generation %u",g->generation);
        G(0,SH_CARD,"Clients 0x%x",g->clients);
        if(g->fetch)G(GP_MODE,SH_TEAL,"Mode %s",g->mode==1?"External":g->mode==2?"Hybrid":"Internal");
        else G(0,SH_DIM,"No external provider");
        if(g->simulated)G(GP_SCENE,SH_TEAL,"%s",scenes[g->scenario]);
        break;
    }
#undef G
}
