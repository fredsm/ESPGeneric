#include "eg_gps.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned starts,stops;
static void idle_provider(uint64_t t){(void)t;}
static uint64_t fake_clock(uint64_t t){return t;}
static esp_err_t power(bool on){if(on)starts++;else stops++;return ESP_OK;}
static size_t sentence(char *out,size_t cap,const char *p)
{
    unsigned sum=0;
    for(const char *q=p;*q;q++)sum^=(uint8_t)*q;
    int n=snprintf(out,cap,"$%s*%02X\r\n",p,sum);
    assert(n>0 && (size_t)n<cap);
    return (size_t)n;
}
static void feed(const char *p,uint64_t now)
{
    unsigned sum=0;
    for(const char *q=p;*q;q++)sum^=(uint8_t)*q;
    char line[128];
    int n=snprintf(line,sizeof(line),"$%s*%02X\r\n",p,sum);
    for(int j=0;j<n;j++)eg_gps_feed(line+j,1,now);
}
int main(void)
{
    eg_gps_t *g=&eg_gps;
    assert(eg_gps_request(GPS_MAP,true,0)==ESP_ERR_NOT_SUPPORTED);
    g->power=power;
    assert(!eg_gps_request(GPS_MAP,true,0));
    assert(!eg_gps_request(GPS_FIND,true,0));
    assert(!eg_gps_request(GPS_LOG,true,0));
    assert(!eg_gps_request(GPS_MAP,false,0));
    assert(starts==1 && !stops);
    feed("GPGSV,2,1,05,01,45,170,26,01,45,170,35",1);
    assert(!g->stream.count);
    feed("GLGSV,2,2,05,02,40,160,48",1);
    assert(!g->stream.count);
    feed("GPGSV,2,2,05,02,40,160,48",1);
    assert(g->stream.count==2 && g->stream.sky[0].signal==48 && g->stream.sky[1].signal==35);
    feed("GNGST,120000,1,1,1,0,1.20,1.60,3.00",1);
    assert(g->stream.sigma==200);
    feed("GLGSV,1,1,01,01,45,100,45",1);
    assert(g->stream.count==3 && g->stream.sky[1].constellation=='L');
    feed("GNGSV,1,1,01,01,45,100,45",1);
    assert(g->stream.count==1 && g->stream.sky[0].constellation=='N');
    g->interval=1;
    for(unsigned i=0;i<1000;i++){
        uint64_t now=(uint64_t)i*1000000+1;
        char rmc[93],gga[93];
        snprintf(rmc,sizeof(rmc),"GNRMC,12%02u%02u,A,0000.000,N,00000.000,E,0,0,010127,,,A",i/60,i%60);
        snprintf(gga,sizeof(gga),"GNGGA,12%02u%02u,0000.000,N,00000.000,E,1,08,0.9,0,M,0,M,,",i/60,i%60);
        feed(rmc,now);feed(gga,now);
        for(unsigned j=0;j<10;j++)eg_gps_poll(now+j*100000);
        assert(eg_gps_qualified());
        if(i==10){assert(g->count==11);g->interval=30;}
    }
    assert(!g->gaps && g->reminder && g->count<GPS_MAX_POINTS);
    eg_gps_poll(1001000000);assert(!g->fresh && g->gaps==1);
    eg_gps_off();assert(!g->clients && stops==1);
    uint32_t old=eg_gps_acquire(GPS_STATUS,0);
    assert(old && !eg_gps_acquire(GPS_STATUS,0));
    assert(eg_gps_release(GPS_STATUS,old,0));
    uint32_t current=eg_gps_acquire(GPS_STATUS,0);
    assert(current && !eg_gps_release(GPS_STATUS,old,0));
    assert(eg_gps_release(GPS_STATUS,current,0));
    g->mode=1;assert(!eg_gps_request(GPS_MANUAL,true,0));
    const char *json="{\"version\":1,\"valid\":true,\"latitude\":0,\"longitude\":-179.999,\"accuracy_m\":2.5,\"timestamp\":\"2027-01-01T00:00:00Z\"}";
    eg_utc_t time={.year=2027,.month=1,.day=1,.second=3};
    assert(!eg_gps_external_json(json,strlen(json),&time,1));
    time.second=0;
    assert(!eg_gps_external_json(json,strlen(json)-1,&time,1));
    assert(!eg_gps_external_feed(false,false,json,strlen(json),&time,1));
    assert(!eg_gps_external_feed(true,true,json,strlen(json),&time,1));
    assert(eg_gps_external_feed(true,false,json,strlen(json),&time,1));
    assert(!eg_gps_external_json(json,strlen(json),&time,2));
    eg_gps_poll(3);assert(eg_gps_qualified() && g->external);
    gps_point_t a=eg_gps_point(),b=a;b.lon=1799990000;
    char batch[220];
    size_t used=sentence(batch,sizeof batch,"GNRMC,000001,A,0000.000,N,00000.000,E,0,0,010127,,,A");
    used+=sentence(batch+used,sizeof(batch)-used,"GNGGA,000001,0000.000,N,00000.000,E,1,08,0.9,0,M,0,M,,");
    time.second=1;
    assert(!eg_gps_external_feed(false,true,batch,used,&time,4));
    assert(eg_gps_external_feed(true,true,batch,used,&time,4));
    assert(!eg_gps_external_feed(true,true,batch,used,&time,5));
    eg_gps_poll(6);assert(g->external && g->live.satellites==8 && g->live.longitude_e7==0);
    double bearing;
    assert(fabs(eg_gps_distance(a,b,&bearing)-222.39)<1 && fabs(bearing-270)<0.01);
    eg_gps_off();assert(starts==stops);
    g->history=true;g->last=a;g->clock_us=fake_clock;
    assert(eg_gps_history_age(eg_gps_epoch_us(&a.utc)+5000000)==5);
    assert(eg_gps_history_age(eg_gps_epoch_us(&a.utc)-1)<0 && !g->last.utc.year);
    gps_point_t line[]={a,b,a,b};
    line[2].flags|=128;
    line[2].lat=line[3].lat=10000000;
    gps_point_t position=a;position.lon=-1799995000;
    gps_progress_t forward,reverse;
    assert(eg_gps_progress(line,4,position,false,&forward));
    assert(eg_gps_progress(line,4,position,true,&reverse));
    assert(forward.segment==0 && forward.offset<0.1 && fabs(forward.along-55.6)<1);
    assert(fabs(forward.remaining-166.8)<1 && fabs(forward.remaining-reverse.along)<0.01);
    assert(fabs(forward.bearing-270)<0.1 && fabs(reverse.bearing-90)<0.1);
    position.lat=5000000;
    assert(eg_gps_progress(line,4,position,false,&forward) && forward.offset>50000);
    line[1].flags|=128;line[3].flags|=128;
    assert(!eg_gps_progress(line,4,position,false,&forward));
    assert(eg_gps_manual_point("-90.0000000,-180.0000000",&a));
    assert(a.lat==-900000000 && a.lon==-1800000000 && eg_gps_place_valid(&a));
    assert(!eg_gps_point_valid(&a) && !a.utc.year);
    assert(eg_gps_manual_point("0,0",&a) && !a.lon && !a.lat);
    assert(!eg_gps_manual_point("91,0",&a) && !eg_gps_manual_point("1,-181",&a));
    assert(!eg_gps_manual_point("1,,2",&a) && !eg_gps_manual_point(",2",&a));
    assert(!eg_gps_manual_point("1.00000001,2",&a));
    assert(!eg_gps_request(GPS_MANUAL,false,0) && starts==stops);
    assert(eg_gps_parse_point("-90.0000000","180","-0.001","2028-02-29T23:59:59.999Z",&a));
    assert(a.alt==-1 && a.utc.millisecond==999);
    assert(eg_gps_parse_point("90","-180",NULL,"2028-03-01T00:00:00Z",&b));
    assert(eg_gps_elapsed(&a,&b)==1000 && !eg_gps_elapsed(&b,&a));
    assert(fabs(eg_gps_distance(a,b,NULL)-20015086.796)<1);
    assert(!eg_gps_parse_point("90.0000001","0",NULL,"2028-02-29T00:00:00Z",&a));
    assert(!eg_gps_parse_point("0","-180.0000001",NULL,"2028-02-29T00:00:00Z",&a));
    assert(!eg_gps_parse_point("0","0",NULL,"2027-02-29T00:00:00Z",&a));
    assert(!eg_gps_parse_point("0","0",NULL,"2027-01-01T00:00:00.99XZ",&a));
    assert(!eg_gps_parse_point("0","0","NaN","2027-01-01T00:00:00Z",&a));
    g->power=NULL;g->read=NULL;
    assert(eg_gps_provider(idle_provider,true)==ESP_ERR_NOT_SUPPORTED);
    assert(!eg_gps_provider(idle_provider,false));
    assert(!eg_gps_request(GPS_MANUAL,true,10));
    assert(eg_gps_provider(NULL,false)==ESP_ERR_INVALID_STATE);
    time.second=0;
    assert(eg_gps_external_feed(true,false,json,strlen(json),&time,11));
    eg_gps_poll(11);assert(g->external && eg_gps_qualified());
    eg_gps_off();assert(!eg_gps_provider(NULL,false) && !g->power && !g->fetch);
    puts("GPS 10000 polls, ownership, stale input, stationary and antimeridian passed");
}
