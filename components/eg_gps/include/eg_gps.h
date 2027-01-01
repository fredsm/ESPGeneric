#pragma once
#include "esp_err.h"
#include "eg_fix.h"
#include <stddef.h>
enum { GPS_MANUAL=1, GPS_MAP=2, GPS_FIND=4, GPS_LOG=8, GPS_STATUS=16, GPS_NAV=32 };
enum { GPS_MAX_POINTS=96, GPS_PLACES=6, GPS_MANUAL_POINT=64, GPS_GROUPS=4 };
typedef struct {
    uint8_t id,elevation,signal;
    uint16_t azimuth;
} gps_sat_t;
typedef struct {
    eg_gnss_fix_t fix;
    eg_gnss_gga_t gga;
    uint64_t last_poll,sky_at;
    char line[EG_GNSS_LINE_BYTES];
    uint8_t length;
    bool polled;
    unsigned bad,good;
    uint8_t visible,count,used,sequence,parts,pending;
    char talker[2];
    gps_sat_t sky[16],stage[16];
    unsigned hdop,sigma;
} gps_stream_t;
typedef struct {int32_t lat,lon,alt;eg_utc_t utc;uint8_t flags;} gps_point_t;
typedef struct {gps_point_t point;char name[16];} gps_place_t;
typedef struct {
    gps_stream_t stream;
    eg_gnss_fix_t live,remote;
    unsigned mode,remote_error;
    uint64_t remote_until,switched;
    bool external;
    void (*fetch)(uint64_t);
    gps_point_t last,car,anchor,track[GPS_MAX_POINTS];
    gps_place_t places[GPS_PLACES];
    struct {int32_t lat,lon;} pack[24];
    unsigned pack_count,speed,saved,suspended;
    char credit[24],name[26],work[26];
    uint8_t editor,group[GPS_PLACES],source,route;
    uint64_t playback_at,checkpoint;
    esp_err_t (*store)(bool write,void *data,size_t size);
    void (*scene)(unsigned);
    uint64_t start,first,previous,due,stationary,refresh;
    unsigned clients,generation,gaps,interval,count,cursor,index,zoom,volume,scenario;
    int pan_x,pan_y;
    bool fresh,paused,split,history,reminder,playing,following,low,dirty,simulated;
    const char *message,*device;
    esp_err_t (*power)(bool on);
    void (*read)(uint64_t now);
} eg_gps_t;
extern eg_gps_t eg_gps;
esp_err_t eg_gps_request(unsigned client,bool on,uint64_t now);
void eg_gps_off(void);
void eg_gps_poll(uint64_t now);
void eg_gps_feed(const void *bytes,size_t length,uint64_t now);
void eg_gps_loss(void);
bool eg_gps_external_json(const char *,size_t,const eg_utc_t *,uint64_t);
bool eg_gps_qualified(void);
gps_point_t eg_gps_point(void);
typedef struct {
    double along,remaining,offset,bearing;
    unsigned segment;
} gps_progress_t;
bool eg_gps_progress(const gps_point_t *points,unsigned count,gps_point_t fix,bool reverse,gps_progress_t *result);
double eg_gps_distance(gps_point_t a,gps_point_t b,double *bearing);
bool eg_gps_manual_point(const char *pair,gps_point_t *out);
bool eg_gps_place_valid(const gps_point_t *p);
bool eg_gps_point_valid(const gps_point_t *p);
uint64_t eg_gps_elapsed(const gps_point_t *a,const gps_point_t *b);
bool eg_gps_parse_point(const char *lat,const char *lon,const char *ele,const char *utc,gps_point_t *out);
