/* Synthetic UTC and positions only. Exercise the production byte parser. */
#include "eg_gps.h"
static esp_err_t sim_gps_store(bool write,void *p,size_t n)
{
    return storage(MG_COUNT+1,write,p,n);
}
static uint64_t simulated_second;
static unsigned starts,stops;
#include "geo_data.inc"
#include "eg_geo.h"
static unsigned aid_fault,aid_commands,backup_at;
static uint8_t receiver_backup[sizeof fixture_database];
static uint64_t sim_clock_us(uint64_t t){return UINT64_C(1798761600000000)+t;}
/* Private simulated receiver. Only synthetic test records reach this adapter.
 * 1 = predictions, 2 = capture, 3 = restore. No transport is opened. */
static int sim_assist(unsigned operation,uint64_t t)
{
    if(!eg_gps.tx_mga || !eg_gps.simulated || !eg_gps.clients || eg_gps.mode==1)return -1;
    uint32_t utc=(uint32_t)(sim_clock_us(t)/1000000);
    const uint8_t *frame=fixture_prediction,*ack=fixture_aid_ack;
    size_t length=sizeof(fixture_prediction);
    if(operation==1){
        if(aid_fault==1 || !eg_geo_prediction(frame,length,2027,1,1+(unsigned)(t/86400000000ULL)))return -1;
    }else if(operation==2){
        if(!eg_geo_database(fixture_database,sizeof fixture_database,17,utc,utc,17))return -1;
        memcpy(receiver_backup,fixture_database,sizeof receiver_backup);backup_at=utc;return 1;
    }else if(operation==3){
        frame=receiver_backup;length=sizeof receiver_backup;ack=fixture_restore_ack;
        if(!eg_geo_database(frame,length,17,backup_at,utc,aid_fault==2?18:17))return -1;
    }else return -1;
    aid_commands++;
    if(aid_fault==3)return 0;
    return eg_geo_ack(frame,length,ack,16)?1:-1;
}
static void seed_file(const char *path,const void *data,size_t n)
{
    node_t *f=add_node(disks,path,false);
    if(f && n<=sizeof(f->bytes)){memcpy(f->bytes,data,n);f->n=n;}
}
static void seed_maps(void)
{
    seed_file("User/map.txt","Synthetic streets",17);
    seed_file("User/incoming.pmtiles",fixture_archive,sizeof(fixture_archive));
    seed_file("User/map.pmtiles",fixture_archive,sizeof(fixture_archive));
    seed_file("User/map.pmtiles.001",fixture_vector,100);
    seed_file("User/map.pmtiles.002",fixture_vector+100,sizeof(fixture_vector)-100);
    add_node(disks,"User/tiles",true);add_node(disks,"User/tiles/16",true);
    add_node(disks,"User/tiles/16/" TILE_X,true);
    seed_file("User/tiles/16/" TILE_X "/" TILE_Y ".png",fixture_png,sizeof(fixture_png));
}
static esp_err_t sim_gps_power(bool on)
{
    if(on){
        starts++;simulated_second=UINT64_MAX;
        if(!lookup(disks,"User/map.egm")){
            seed_maps();
            node_t *pack=add_node(disks,"User/map.egm",false);
            static const int32_t line[][2]={{377495000,-1224220000},{377495000,-1224110000},{377508000,-1224110000},
                {377508000,-1224220000},{377518000,-1224220000},{377518000,-1224110000},
                {377485000,-1224110000},{377485000,-1224200000},{377525000,-1224200000},
                {377525000,-1224178000},{377480000,-1224178000},{377480000,-1224153000},
                {377525000,-1224153000},{377525000,-1224128000},{377480000,-1224128000},
                {377480000,-1224230000},{377530000,-1224110000}};
            if(pack){
                memcpy(pack->bytes,"EGM1Synthetic grid",18);
                memcpy(pack->bytes+28,line,sizeof(line));pack->n=28+sizeof(line);
            }
        }
    }
    else stops++;
    return ESP_OK;
}
static unsigned generated_bytes;
static void wire(const char *payload,uint64_t t,bool bad)
{
    char sentence[128];
    unsigned crc=0;
    for(const char *p=payload;*p;p++)crc^=(unsigned char)*p;
    int n=snprintf(sentence,sizeof(sentence),"$%s*%02X\r\n",payload,crc^(unsigned)bad);
    assert(n>5 && (unsigned)n<sizeof(sentence));
    generated_bytes+=(unsigned)n;
    eg_gps_feed(sentence,5,t);
    eg_gps_feed(sentence+5,n-5,t);
}
static void sim_gps_read(uint64_t t)
{
    uint64_t elapsed=(t-eg_gps.start)/1000000;
    unsigned scene=eg_gps.scenario;
    if(scene==4 || (scene==0 && elapsed<3) || (scene==3 && elapsed%18>=6))return;
    uint64_t sec=t/1000000;
    if(simulated_second==sec)return;
    simulated_second=sec;
    char payload[96],utc[12];
    snprintf(utc,sizeof(utc),"%02u%02u%02u",(unsigned)(sec/3600%24),(unsigned)(sec/60%60),(unsigned)(sec%60));
    unsigned move=scene==1?0:(unsigned)(elapsed%120)*(scene==2?80:8);
    snprintf(payload,sizeof(payload),"GNRMC,%s,A,3745.%04u,N,12225.%04u,W,%u.0,321.0,010127,,,A",utc,move,move,scene==1?0:scene==2?32:3);
    wire(payload,t,scene==5);
    snprintf(payload,sizeof(payload),"GNGGA,%s,3745.%04u,N,12225.%04u,W,1,08,0.9,12.3,M,0,M,,",utc,move,move);
    wire(payload,t,scene==5);
    if(scene==5)return;
    wire("GNGSA,A,3,02,03,05,07,12,15,19,24,,,,,1.4,0.9,1.0",t,false);
    wire("GPGSV,2,1,08,02,60,011,42,03,21,145,28,05,77,218,48,07,32,044,30",t,false);
    wire("GPGSV,2,2,08,12,65,302,40,15,13,178,22,19,44,095,38,24,12,256,20",t,false);
    snprintf(payload,sizeof(payload),"GNGST,%s,1,1,1,0,1.2,1.6,3.0",utc);
    wire(payload,t,false);
}
static void external_fixture(uint64_t t)
{
    if(eg_gps.scenario==5)return;
    unsigned sec=(unsigned)(t/1000000%86400);
    eg_utc_t clock={.year=2027,.month=1,.day=1,.hour=sec/3600,.minute=sec/60%60,.second=sec%60};
    char json[240];
    int n=snprintf(json,sizeof(json),"{\"version\":1,\"valid\":true,\"latitude\":37.75,\"longitude\":-122.4167,\"accuracy_m\":5,\"timestamp\":\"2027-01-01T%02u:%02u:%02uZ\"}",clock.hour,clock.minute,clock.second);
    if(!eg_gps.remote.valid || eg_gps.remote.utc.second!=clock.second)
        eg_gps_external_feed(true,false,json,n,&clock,t);
}
static void gps_scenario(unsigned scene)
{
    eg_gps.scenario=scene%6;simulated_second=UINT64_MAX;eg_gps_loss();
    eg_gps.start=now;if(eg_gps.first)eg_gps.first=now;eg_gps.generation++;
}
