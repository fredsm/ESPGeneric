/* Explicit little-endian desktop/ESP fixtures. No disk structures contain pointers. */
#ifdef EG_GEO
static bool geo_space(eg_inspector_t *x,size_t need);
#define TRACK_PATH trips[geo.trip]
#define GPX_PATH exports[geo.trip]
#else
#define TRACK_PATH "User/track.egt"
#define GPX_PATH "User/track.gpx"
#endif
typedef struct {
    uint32_t version;
    gps_point_t last,car;
    gps_place_t places[GPS_PLACES];
    uint8_t history;
} gps_saved_t;
typedef struct {
    gps_saved_t base;
    uint8_t group[GPS_PLACES],source,reserved;
    uint32_t checksum;
} gps_checkpoint_t;
_Static_assert(sizeof(gps_checkpoint_t)<=320,"GPS checkpoint exceeds manager store");
static uint32_t gps_checksum(const void *ptr,size_t n)
{
    const uint8_t *bytes=ptr;
    uint32_t sum=17;
    for(size_t i=0;i<n;i++)sum=sum*33+bytes[i];
    return sum;
}
static void gps_restore(void)
{
    eg_gps_t *g=&eg_gps;
    gps_checkpoint_t record={0};
    gps_saved_t *data=&record.base;
    if(!g->store)return;
    if(g->store(false,&record,sizeof(record))){
        /* Accept exact v1 length only. Do not write during migration. */
        if(g->store(false,data,sizeof(*data)) || data->version!=1)return;
        memset(record.group,0,sizeof(record.group));record.source=0;
    }else if(data->version!=2 || record.source>2 ||
             record.checksum!=gps_checksum(&record,offsetof(gps_checkpoint_t,checksum)))return;
    if(data->history>1)return;
    g->history=data->history;
    if(g->history && eg_gps_point_valid(&data->last)){g->last=data->last;g->source=record.source;}
    if(eg_gps_point_valid(&data->car))g->car=data->car;
    for(unsigned i=0;i<GPS_PLACES;i++){
        gps_place_t *p=&data->places[i];
        if(record.group[i]<GPS_GROUPS && eg_gps_place_valid(&p->point) &&
           p->name[0] && memchr(p->name,0,sizeof(p->name))){
            g->places[i]=*p;g->group[i]=record.group[i];
        }
    }
}
static esp_err_t gps_save(void)
{
    eg_gps_t *g=&eg_gps;
    gps_checkpoint_t data={.base={.version=2,.last=g->last,.car=g->car,.history=g->history},
        .source=g->history?g->source:0};
    memcpy(data.base.places,g->places,sizeof(data.base.places));
    memcpy(data.group,g->group,sizeof(data.group));
    data.checksum=gps_checksum(&data,offsetof(gps_checkpoint_t,checksum));
    return g->store?g->store(true,&data,sizeof(data)):ESP_OK;
}
static size_t gps_chunk(eg_inspector_t *x,size_t requested)
{
    size_t grant=x->grant?x->grant(eg_gps.low):0;
    return grant<requested?grant:requested;
}
static esp_err_t gps_read_record(eg_inspector_t *x,eg_fs_handle_t h,void *data,size_t n,size_t *done)
{
    *done=0;
    while(*done<n){
        size_t part=0,chunk=gps_chunk(x,n-*done);
        if(!chunk || eg_fs_read(x->fs,IX_OWNER,h,(uint8_t*)data+*done,chunk,&part))return ESP_FAIL;
        if(!part)break;
        *done+=part;
    }
    return ESP_OK;
}
static esp_err_t gps_begin_file(eg_inspector_t *x,const char *name,eg_fs_handle_t *h)
{
    uint8_t id=disk_id(x,eg_gps.volume);
    if(x->stage || !gps_chunk(x,1) || !generation(x,eg_gps.volume))return ESP_ERR_INVALID_STATE;
    eg_fs_info_t info;
    if(eg_fs_stat(x->fs,id,IX_ROOT,&info)==ESP_ERR_NOT_FOUND && eg_fs_mkdir(x->fs,id,IX_ROOT))return ESP_FAIL;
    return eg_fs_open(x->fs,IX_OWNER,id,name,IX_CREATE,h);
}
static esp_err_t gps_write(eg_inspector_t *x,eg_fs_handle_t h,const void *data,size_t n)
{
    size_t done=0;
    while(done<n){
        size_t out=0,chunk=gps_chunk(x,n-done);
        if(!chunk || eg_fs_write(x->fs,IX_OWNER,h,(const uint8_t*)data+done,chunk,&out) || !out)return ESP_FAIL;
        done+=out;
    }
    return ESP_OK;
}
typedef struct {gps_point_t p;uint32_t sum;} gps_record_t;
static uint32_t point_sum(const gps_point_t *p)
{
    return gps_checksum(p,sizeof(*p));
}
static uint32_t log_generation;
static esp_err_t track_sync(eg_inspector_t *x,bool create)
{
    eg_gps_t *g=&eg_gps;
    uint8_t id=disk_id(x,g->volume);
    eg_fs_handle_t h;
#ifdef EG_GEO
    if((create || g->dirty) && !geo_space(x,create?4+g->capacity*sizeof(gps_record_t):
        (g->count-g->saved)*sizeof(gps_record_t)))return ESP_ERR_INVALID_STATE;
#endif
    if(create){
        esp_err_t e=gps_begin_file(x,TRACK_PATH,&h);
        if(e)return e;
        log_generation=generation(x,g->volume);g->saved=0;
        e=gps_write(x,h,"EGT1",4);
        return eg_fs_close(x->fs,IX_OWNER,h)?ESP_FAIL:e;
    }
    if(!g->dirty)return ESP_OK;
    eg_fs_info_t info;
    if(x->stage || generation(x,g->volume)!=log_generation || eg_fs_stat(x->fs,id,TRACK_PATH,&info) ||
       info.size!=4+g->saved*sizeof(gps_record_t))return ESP_ERR_INVALID_STATE;
    if(eg_fs_open(x->fs,IX_OWNER,id,TRACK_PATH,EG_FS_OPEN_WRITE|EG_FS_OPEN_APPEND,&h))return ESP_FAIL;
    unsigned n=g->saved;
    esp_err_t e=ESP_OK;
    while(n<g->count && !e){
        gps_record_t rec={.p=g->track[n++]};rec.sum=point_sum(&rec.p);
        e=gps_write(x,h,&rec,sizeof(rec));
    }
    if(eg_fs_close(x->fs,IX_OWNER,h))return ESP_FAIL;
    if(!e){g->saved=n;g->dirty=false;}
    return e;
}
static esp_err_t track_recover(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    eg_fs_handle_t h;size_t n=0;char magic[4];
    if(x->stage || g->count || eg_fs_open(x->fs,IX_OWNER,disk_id(x,g->volume),TRACK_PATH,EG_FS_OPEN_READ,&h))return ESP_FAIL;
    esp_err_t e=gps_read_record(x,h,magic,4,&n);
    if(!e && n==4 && !memcmp(magic,"EGT1",4)){
        while(g->count<g->capacity){
            gps_record_t rec;
            e=gps_read_record(x,h,&rec,sizeof(rec),&n);
            if(e || n!=sizeof(rec) || rec.sum!=point_sum(&rec.p) || !eg_gps_point_valid(&rec.p))break;
            g->track[g->count++]=rec.p;
        }
    }
    if(g->count==g->capacity){
        uint8_t extra;
        if(gps_read_record(x,h,&extra,1,&n) || n){g->count=0;e=ESP_ERR_NO_MEM;}
    }
    g->cursor=0;
    if(eg_fs_close(x->fs,IX_OWNER,h) || !g->count)return ESP_FAIL;
    return e;
}
static esp_err_t track_export(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    uint8_t id=disk_id(x,g->volume);
    eg_fs_info_t info;
    if(eg_fs_stat(x->fs,id,GPX_PATH,&info)!=ESP_ERR_NOT_FOUND)return ESP_ERR_INVALID_STATE;
    eg_fs_handle_t h;
    if(gps_begin_file(x,IX_ROOT IX_TEMP,&h))return ESP_FAIL;
    const char *head="<gpx version=\"1.1\" creator=\"ESPGeneric\" xmlns=\"http://www.topografix.com/GPX/1/1\"><trk><trkseg>";
    esp_err_t e=gps_write(x,h,head,strlen(head));
    for(unsigned i=0;i<g->count && !e;i++){
        gps_point_t *p=&g->track[i];eg_utc_t t=p->utc;
        char lat[20],lon[20],row[192],ele[36]="";
        gps_coord(lat,sizeof(lat),p->lat);gps_coord(lon,sizeof(lon),p->lon);
        if(p->flags&EG_GNSS_ALTITUDE){
            unsigned mm=p->alt<0?(unsigned)-(int64_t)p->alt:(unsigned)p->alt;
            snprintf(ele,sizeof(ele),"<ele>%s%u.%03u</ele>",p->alt<0?"-":"",mm/1000,mm%1000);
        }
        int n=snprintf(row,sizeof(row),"%s<trkpt lat=\"%s\" lon=\"%s\">%s<time>%04u-%02u-%02uT%02u:%02u:%02u.%03uZ</time></trkpt>\n",
            i && (p->flags&128)?"</trkseg><trkseg>":"",lat,lon,ele,t.year,t.month,t.day,t.hour,t.minute,t.second,t.millisecond);
        e=n<0 || n>=(int)sizeof(row)?ESP_FAIL:gps_write(x,h,row,n);
    }
    const char *end="</trkseg></trk></gpx>";
    if(!e)e=gps_write(x,h,end,strlen(end));
    if(eg_fs_close(x->fs,IX_OWNER,h))return ESP_FAIL;
    return e?e:eg_fs_rename(x->fs,id,IX_ROOT IX_TEMP,GPX_PATH);
}
/* Read the firmware GPX 1.1 track subset. Parse a bounded point at a time,
 * reject unsupported markup and never replace an active recording. */
static char *gps_until(char **cursor,const char *delimiter)
{
    char *start=*cursor,*end=strstr(start,delimiter);
    if(!end)return NULL;
    *end=0;*cursor=end+strlen(delimiter);
    return start;
}
#ifdef EG_GEO
#include "geo_places.inc"
#endif
static esp_err_t track_import(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    eg_fs_handle_t h;
    if(g->count || (g->clients&GPS_LOG) || x->stage ||
       eg_fs_open(x->fs,IX_OWNER,disk_id(x,g->volume),GPX_PATH,EG_FS_OPEN_READ,&h))return ESP_FAIL;
    unsigned count=0,len=0;
    bool complete=false;
    char *line=(char*)x->data;
    for(;;){
        size_t n=0;
        size_t chunk=gps_chunk(x,sizeof(x->verify));
        if(!chunk || eg_fs_read(x->fs,IX_OWNER,h,x->verify,chunk,&n))break;
        if(!n){
            line[len]=0;
            complete=count && !strcmp(line,"</trkseg></trk></gpx>");
            break;
        }
        for(unsigned i=0;i<n;i++){
            char c=(char)x->verify[i];
            if(!c || len>=sizeof(x->data)-1)goto done;
            if(c=='\r')continue;
            if(c!='\n'){line[len++]=c;continue;}
            line[len]=0;len=0;
            if(!line[0])continue;
            if(count==g->capacity || strchr(line,'&') || strstr(line,"<!"))goto done;
            char *p=line;
            if(!count){
                if(strncmp(p,"<gpx ",5) || !gps_until(&p,"<trk><trkseg>"))goto done;
            }
            bool split=!strncmp(p,"</trkseg><trkseg>",17);
            if(split)p+=17;
            if(strncmp(p,"<trkpt lat=\"",12))goto done;
            p+=12;
            char *lat=gps_until(&p,"\" lon=\"");
            char *lon=gps_until(&p,"\">");
            char *ele=NULL;
            if(!strncmp(p,"<ele>",5)){
                p+=5;ele=gps_until(&p,"</ele>");if(!ele)goto done;
            }
            if(strncmp(p,"<time>",6))goto done;
            p+=6;
            char *utc=gps_until(&p,"</time></trkpt>");
            gps_point_t point;
            if(*p || !eg_gps_parse_point(lat,lon,ele,utc,&point))goto done;
            if(!count || split)point.flags|=128;
            g->track[count++]=point;
        }
    }
done:
    if(eg_fs_close(x->fs,IX_OWNER,h) || !complete)return ESP_FAIL;
    g->count=count;g->cursor=0;return ESP_OK;
}
static esp_err_t map_load(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    uint8_t id=disk_id(x,g->volume);
    eg_fs_info_t v;
    if(x->stage || eg_fs_stat(x->fs,id,"User/map.egm",&v) || v.size<44 || v.size>220 ||
       (v.size-28)%8 || v.size>sizeof(x->data))return ESP_FAIL;
    eg_fs_handle_t h;size_t n=0;
    if(eg_fs_open(x->fs,IX_OWNER,id,"User/map.egm",EG_FS_OPEN_READ,&h))return ESP_FAIL;
    esp_err_t err=gps_read_record(x,h,x->data,v.size,&n);
    if(eg_fs_close(x->fs,IX_OWNER,h) || err || n!=v.size)return ESP_FAIL;
    if(memcmp(x->data,"EGM1",4) || !x->data[4] || x->data[27])return ESP_ERR_INVALID_ARG;
    unsigned count=(unsigned)(v.size-28)/8;
    for(unsigned i=0;i<count;i++){
        int32_t p[2];memcpy(p,x->data+28+i*8,8);
        if(p[0]<-900000000 || p[0]>900000000 || p[1]<-1800000000 || p[1]>1800000000)return ESP_ERR_INVALID_ARG;
    }
    memcpy(g->credit,x->data+4,24);memcpy(g->pack,x->data+28,v.size-28);
    g->pack_count=count;g->pan_x=g->pan_y=0;
    return ESP_OK;
}
