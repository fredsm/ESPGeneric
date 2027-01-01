/* Callisto 38e51cb gps_snapshot, gps_nmea_diagnostics and track_sampling
 * adapted to the ESPGeneric monotonic clock. See simulator/CALLISTO-LICENSE.txt. */
#include "eg_gps.h"
#include <math.h>
#include <string.h>
typedef gps_stream_t stream_t;
static void diagnostics(stream_t *,char **,size_t,uint64_t);
#define EG_STREAM_DIAGNOSTICS
#include "../eg_gnss/stream.inc"
#include "external.inc"
eg_gps_t eg_gps={.interval=5,.zoom=16,.track=eg_gps.base,.capacity=GPS_BASE_POINTS,
    .memory={32768,1048576,20}};
bool eg_gps_parse_point(const char *lat,const char *lon,const char *ele,const char *utc,gps_point_t *out)
{
    int64_t a,b,z=0;
    if(!lat || !lon || !utc || !out || (strlen(utc)!=20 && strlen(utc)!=24) ||
       !decimal(lat,7,true,900000000,&a) || !decimal(lon,7,true,1800000000,&b) ||
       (ele && !decimal(ele,3,true,99999999,&z)))return false;
    char iso[23];iso[0]='"';memcpy(iso+1,utc,19);iso[20]='Z';iso[21]='"';iso[22]=0;
    gps_point_t p={.lat=a,.lon=b,.alt=z,.flags=ele?EG_GNSS_ALTITUDE:0};
    if(!timestamp(iso,&p.utc))return false;
    if(utc[19]=='.'){
        if(strlen(utc)!=24 || utc[23]!='Z')return false;
        for(int i=20;i<23;i++){
            if(utc[i]<'0'||utc[i]>'9')return false;
            p.utc.millisecond=p.utc.millisecond*10+utc[i]-'0';
        }
    }else if(utc[19]!='Z' || utc[20])return false;
    *out=p;return true;
}

uint64_t eg_gps_epoch_us(const eg_utc_t *t)
{
    if(!t || !eg_utc_valid(t))return 0;
    return ((uint64_t)epoch(t)+946684800)*1000000+t->millisecond*1000;
}
int64_t eg_gps_history_age(uint64_t now)
{
    eg_gps_t *g=&eg_gps;
    uint64_t then=eg_gps_epoch_us(&g->last.utc);
    if(!then || !g->history || !g->clock_us)return -1;
    uint64_t current=g->clock_us(now);
    if(!current)return -1;
    if(current<then){g->last=(gps_point_t){0};g->source=0;return -1;}
    return (current-then)/1000000;
}
/* One authenticated response per call. A private parser prevents sentence
 * fragments or a partial GGA from mixing with a wired or previous fix. */
bool eg_gps_external_feed(bool authenticated,bool nmea,const char *data,size_t n,const eg_utc_t *clock,uint64_t now)
{
    eg_gps_t *g=&eg_gps;
    if(!authenticated || !g->clients || !g->mode || !data || !n || n>384 || !clock || !eg_utc_valid(clock)){
        g->rejected++;return false;
    }
    if(!nmea){
        bool ok=eg_gps_external_json(data,n,clock,now);
        if(!ok)g->rejected++;
        return ok;
    }
    stream_t batch={.polled=true,.last_poll=now};
    for(size_t i=0;i<n;i++)consume(&batch,(uint8_t)data[i],now);
    eg_gnss_fix_t fix;
    if(batch.bad || batch.length || stream_snapshot(&batch,now,&fix) || !fix.quality || fix.satellites<4){
        g->rejected++;return false;
    }
    uint64_t t=eg_gps_epoch_us(&fix.utc),current=eg_gps_epoch_us(clock);
    if(!t || t>current || current-t>2000000 || (g->remote.valid && t<=eg_gps_epoch_us(&g->remote.utc))){
        g->rejected++;return false;
    }
    g->remote=fix;g->remote_error=batch.sigma;g->remote_until=now+2000000-(current-t);
    return true;
}
static int number(const char *s,int max)
{
    int64_t v;
    return decimal(s,0,false,max,&v)?(int)v:-1;
}
static void diagnostics(stream_t *s,char **f,size_t n,uint64_t now)
{
    const char *tag=f[0]+2;
    s->good++;
    if(!strcmp(tag,"GGA") && n>8){
        int64_t d;
        s->hdop_at=now;
        s->hdop=decimal(f[8],2,false,99999,&d)?(unsigned)d:0;
    }
    if(!strcmp(tag,"GST") && n>=9){
        int64_t a,b;
        s->sigma_at=now;
        s->sigma=decimal(f[6],2,false,999999,&a)&&decimal(f[7],2,false,999999,&b)?
            (unsigned)hypot((double)a,(double)b):0;
    }
    if(!strcmp(tag,"GSA") && n>=15){
        s->used_at=now;s->used=0;
        for(unsigned i=3;i<15;i++)if(number(f[i],999)>0)s->used++;
    }
    if(strcmp(tag,"GSV") || n<4)return;
    int parts=number(f[1],32),seq=number(f[2],32),visible=number(f[3],128);
    if(seq<1 || seq>parts || visible<0)return;
    if(seq==1){
        s->sequence=0;s->parts=parts;s->pending=0;
        memcpy(s->talker,f[0],2);
    }
    if(seq!=s->sequence+1 || parts!=s->parts || memcmp(s->talker,f[0],2))return;
    for(size_t i=4;i+3<n;i+=4){
        int id=number(f[i],255),el=number(f[i+1],90),az=number(f[i+2],359),cn=number(f[i+3],99);
        if(id<1||el<0||az<0||cn<0)continue;
        unsigned j=0;
        while(j<s->pending && s->stage[j].id!=id)j++;
        if(j<s->pending){
            if(s->stage[j].signal>=cn)continue;
        }else if(j==16){
            if(s->stage[15].signal>=cn)continue;
            j--;
        }else s->pending++;
        while(j && s->stage[j-1].signal<cn){s->stage[j]=s->stage[j-1];j--;}
        s->stage[j]=(gps_sat_t){id,el,cn,az,f[0][1],(uint32_t)(now/1000)};
    }
    if(++s->sequence==parts){
        /* Merge complete per-constellation cycles. A GN aggregate replaces
         * individual reports instead of being added to them. */
        unsigned keep=0;
        for(unsigned k=0;k<s->count;k++){
            gps_sat_t old=s->sky[k];
            if(f[0][1]!='N' && old.constellation!='N' && old.constellation!=f[0][1] &&
               (uint32_t)(now/1000)-old.observed_ms<=5000)s->sky[keep++]=old;
        }
        unsigned limit=eg_gps.sat_limit;
        if(!limit || limit>16)limit=16;
        if(keep>limit)keep=limit;
        for(unsigned k=0;k<s->pending;k++){
            unsigned pos=keep;
            if(keep==limit){
                if(s->sky[keep-1].signal>=s->stage[k].signal)continue;
                pos--;
            }else keep++;
            while(pos && s->sky[pos-1].signal<s->stage[k].signal){
                s->sky[pos]=s->sky[pos-1];pos--;
            }
            s->sky[pos]=s->stage[k];
        }
        s->visible=visible>(int)keep?(unsigned)visible:keep;s->count=keep;s->sky_at=now;
    }
}
void eg_gps_loss(void)
{
    eg_gps_t *g=&eg_gps;
    invalidate(&g->stream);g->stream.length=0;g->stream.count=0;g->stream.sequence=0;
    g->stream.used=g->stream.visible=0;g->stream.sigma=g->stream.hdop=0;
    g->remote.valid=false;g->external=false;g->fresh=false;g->split=true;g->stationary=0;
}
static esp_err_t remote_power(bool on){(void)on;return ESP_OK;}
esp_err_t eg_gps_provider(void (*poll)(uint64_t),bool hybrid)
{
    eg_gps_t *g=&eg_gps;
    if(g->clients)return ESP_ERR_INVALID_STATE;
    if(hybrid && (!poll || !g->read || !g->power || g->power==remote_power))return ESP_ERR_NOT_SUPPORTED;
    if(g->power==remote_power)g->power=NULL;
    if(!g->power && poll)g->power=remote_power;
    g->fetch=poll;g->mode=!poll?0:hybrid?2:1;
    eg_gps_loss();
    return ESP_OK;
}
esp_err_t eg_gps_request(unsigned client,bool on,uint64_t now)
{
    eg_gps_t *g=&eg_gps;
    if(!client || client>63 || (on && (client&(client-1))))return ESP_ERR_INVALID_ARG;
    unsigned mask=on?g->clients|client:g->clients&~client;
    if(mask==g->clients)return ESP_OK;
    if(!mask || !g->clients){
        if(!g->power)return ESP_ERR_NOT_SUPPORTED;
        esp_err_t e=g->mode==1 && g->fetch?ESP_OK:g->power(on);
        if(e)return e;
        g->generation++;eg_gps_loss();
        g->stream=(stream_t){0};g->live=(eg_gnss_fix_t){0};g->start=now;g->first=0;
    }
    if(on){
        if(!++g->serial)g->serial++;
        g->holds[__builtin_ctz(client)]=g->serial;
    }else for(unsigned i=0;i<6;i++)if(client&(1u<<i))g->holds[i]=0;
    g->clients=mask;
    return ESP_OK;
}
uint32_t eg_gps_acquire(unsigned client,uint64_t now)
{
    if((client&eg_gps.clients) || eg_gps_request(client,true,now))return 0;
    return eg_gps.holds[__builtin_ctz(client)];
}
bool eg_gps_release(unsigned client,uint32_t token,uint64_t now)
{
    if(!token || !client || client>32 || (client&(client-1)) ||
       eg_gps.holds[__builtin_ctz(client)]!=token)return false;
    return !eg_gps_request(client,false,now);
}
void eg_gps_off(void)
{
    eg_gps.suspended=0;
    if(eg_gps.clients && eg_gps_request(eg_gps.clients,false,0))eg_gps.message="Receiver close failed";
    eg_gps.paused=false;eg_gps.following=false;
}
void eg_gps_feed(const void *bytes,size_t length,uint64_t now)
{
    if(!eg_gps.clients || !bytes)return;
    eg_gps.received+=(unsigned)length;
    const uint8_t *p=bytes;
    for(size_t j=0;j<length;j++)consume(&eg_gps.stream,p[j],now);
}
bool eg_gps_qualified(void)
{
    return eg_gps.fresh && (eg_gps.external || (eg_gps.live.quality && eg_gps.live.satellites>=4));
}
gps_point_t eg_gps_point(void)
{
    eg_gnss_fix_t *f=&eg_gps.live;
    return (gps_point_t){f->latitude_e7,f->longitude_e7,f->altitude_mm,f->utc,f->available};
}
/* Callisto waypoint_groups permits unknown UTC for hand-entered positions.
 * Keep these outside the valid live fix and track record domains. */
bool eg_gps_manual_point(const char *pair,gps_point_t *out)
{
    if(!pair || !out)return false;
    const char *comma=strchr(pair,',');
    if(!comma || comma==pair || comma-pair>11 || strlen(comma+1)>12)return false;
    char lat[12]={0};
    memcpy(lat,pair,comma-pair);
    int64_t a,b;
    if(!decimal(lat,7,true,900000000,&a) || !decimal(comma+1,7,true,1800000000,&b))return false;
    *out=(gps_point_t){.lat=a,.lon=b,.flags=GPS_MANUAL_POINT};
    return true;
}
bool eg_gps_place_valid(const gps_point_t *p)
{
    return eg_gps_point_valid(p) || (p->flags==GPS_MANUAL_POINT && !p->utc.year &&
        p->lat>=-900000000 && p->lat<=900000000 && p->lon>=-1800000000 && p->lon<=1800000000);
}
bool eg_gps_point_valid(const gps_point_t *p)
{
    return p->lat>=-900000000 && p->lat<=900000000 && p->lon>=-1800000000 &&
        p->lon<=1800000000 && eg_utc_valid(&p->utc);
}
uint64_t eg_gps_elapsed(const gps_point_t *a,const gps_point_t *b)
{
    if(!eg_gps_point_valid(a)||!eg_gps_point_valid(b))return 0;
    int64_t ms=(epoch(&b->utc)-epoch(&a->utc))*1000+b->utc.millisecond-a->utc.millisecond;
    return ms>0?(uint64_t)ms*1000:0;
}
double eg_gps_distance(gps_point_t a,gps_point_t b,double *bearing)
{
    const double rad=3.141592653589793/1800000000.;
    double lat=a.lat*rad,end=b.lat*rad,dl=((double)b.lon-a.lon)*rad;
    double y=sin(dl)*cos(end),x=cos(lat)*sin(end)-sin(lat)*cos(end)*cos(dl);
    if(bearing)*bearing=fmod(360+atan2(y,x)*57.29577951308232,360);
    return 6371000*atan2(hypot(x,y),sin(lat)*sin(end)+cos(lat)*cos(end)*cos(dl));
}
/* Adapted from Callisto src/map_route.cpp, 38e51cb. Keep progress local
 * to one connected segment. Two bounded passes avoid a cumulative array. */
static gps_point_t interpolate(gps_point_t a,gps_point_t b,double fraction)
{
    double turn=3600000000.;
    a.lat=(int32_t)(a.lat+((double)b.lat-a.lat)*fraction);
    a.lon=(int32_t)remainder(a.lon+remainder((double)b.lon-a.lon,turn)*fraction,turn);
    return a;
}
bool eg_gps_progress(const gps_point_t *p,unsigned count,gps_point_t fix,bool reverse,gps_progress_t *r)
{
    if(!r || !p || count<2 || count>GPS_MAX_POINTS || !eg_gps_point_valid(&fix))return false;
    double best=1e100,fraction=0;
    unsigned i=0;
    for(unsigned j=1;j<count;j++){
        gps_point_t a=p[j-1],b=p[j];
        if(!eg_gps_point_valid(&a) || !eg_gps_point_valid(&b))return false;
        if(b.flags&128)continue;
        double scale=fmax(1e-6,cos(((double)a.lat+b.lat)*8.726646259971648e-10));
        double dx=remainder((double)b.lon-a.lon,3600000000.)*scale,dy=(double)b.lat-a.lat;
        double x=remainder((double)fix.lon-a.lon,3600000000.)*scale,y=(double)fix.lat-a.lat;
        double length=dx*dx+dy*dy;
        if(!length)continue;
        double t=fmax(0,fmin(1,(x*dx+y*dy)/length));
        double d=eg_gps_distance(fix,interpolate(a,b,t),NULL);
        if(d<best){best=d;i=j;fraction=t;}
    }
    if(!i)return false;
    unsigned first=i-1,last=i;
    while(first && !(p[first].flags&128))first--;
    while(last+1<count && !(p[last+1].flags&128))last++;
    double along=0,remaining=0,look=30;
    gps_point_t target=p[reverse?first:last];
    for(unsigned j=first+1;j<=last;j++){
        unsigned k=reverse?last-(j-first-1):j;
        gps_point_t a=p[reverse?k:k-1],b=p[reverse?k-1:k];
        double length=eg_gps_distance(a,b,NULL);
        double part=k==i?(reverse?1-fraction:fraction):((reverse?k>i:k<i)?1:0);
        along+=part*length;
        double ahead=(1-part)*length;
        remaining+=ahead;
        if(look>0 && ahead>=look)target=interpolate(a,b,part+look/length);
        look-=ahead;
    }
    *r=(gps_progress_t){.segment=i-1,.offset=best,.along=along,.remaining=remaining};
    eg_gps_distance(fix,target,&r->bearing);
    return true;
}
void eg_gps_poll(uint64_t now)
{
    eg_gps_t *g=&eg_gps;stream_t *s=&g->stream;
    if(!g->clients)return;
    if(s->polled && now==s->last_poll)return;
    if(s->polled && (now<s->last_poll || now-s->last_poll>EG_GNSS_POLL_MAX_GAP_US)){
        g->gaps++;eg_gps_loss();
    }
    s->polled=true;s->last_poll=now;
    if(g->read && g->mode!=1)g->read(now);
    if(g->mode && g->fetch)g->fetch(now);
    if(now-s->sigma_at>EG_GNSS_MAX_AGE_US)s->sigma=0;
    if(now-s->hdop_at>EG_GNSS_MAX_AGE_US)s->hdop=0;
    if(now-s->used_at>5000000)s->used=0;
    unsigned live=0;
    for(unsigned i=0;i<s->count;i++)if((uint32_t)(now/1000)-s->sky[i].observed_ms<=5000)
        s->sky[live++]=s->sky[i];
    s->count=live;
    if(now-s->sky_at>5000000)s->visible=0;
    g->fresh=g->mode!=1 && !stream_snapshot(s,now,&g->live);
    bool remote=g->mode && g->remote.valid && now>=g->remote.sampled_us && now<=g->remote_until &&
        (!g->fresh || g->live.satellites<4 || (g->external && now-g->switched<5000000));
    if(remote!=g->external){g->generation++;g->split=true;g->external=remote;g->switched=now;}
    if(remote){g->live=g->remote;g->fresh=true;}
    if(!eg_gps_qualified()){g->split=true;g->stationary=0;return;}
    if(!g->first)g->first=now;
    gps_point_t p=eg_gps_point();
    if(g->sync_time && g->observe && !g->external && !g->simulated && now>=g->sync_due){
        g->sync_due=now+60000000;
        g->observe(eg_gps_epoch_us(&p.utc),g->live.sampled_us,now);
    }
    if(g->history && (!g->clock_us || !g->clock_us(now) || eg_gps_epoch_us(&p.utc)<=g->clock_us(now))){g->last=p;g->source=g->external?2:1;}
    if(!(g->clients&GPS_LOG) || g->paused)return;
    if(!g->stationary || eg_gps_distance(g->anchor,p,NULL)>3){
        g->anchor=p;g->stationary=now;g->reminder=false;
    }else if(now-g->stationary>=900000000)g->reminder=true;
    if(now<g->due || (g->count && g->previous==g->live.sampled_us))return;
    if(g->count>=g->capacity){
        g->paused=true;g->message="Track full - save";return;
    }
    if(g->split)p.flags|=128;
    g->track[g->count++]=p;g->split=false;g->dirty=true;
    if(g->count>g->saved && g->count-g->saved>g->queue_peak)g->queue_peak=g->count-g->saved;
    g->previous=g->live.sampled_us;g->due=now+(uint64_t)g->interval*1000000;
}
