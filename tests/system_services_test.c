#include <assert.h>
#include <string.h>
#include <errno.h>
#include "eg_system_info.h"
#include "eg_system_diagnostics.h"
#include "eg_time_rtc.h"
#include "eg_time_gnss.h"
#include "eg_time_sntp.h"
#include "eg_system.h"
#include "eg_memory.h"
#include "eg_board.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "fcntl.h"
static uint64_t now=10000000,wall;
static unsigned sets,gets,heap_reads;
static bool fail_set,fail_get,source_fail;
static const eg_system_info_t info={.project="ESPGeneric",.version="test",.sdk="5.5.2",.reset_reason=4};
static const eg_board_info_t board={.id="generic",.variant="f4r0",.target="test",.configured_flash_mb=4,.routing_verified=true};
static const eg_platform_info_t platform={.architecture="test"};
const eg_system_info_t *eg_system_info(void){return &info;}
uint64_t eg_system_uptime_us(void){return now;}
const eg_board_info_t *eg_board_info(void){return &board;}
const eg_platform_info_t *eg_platform_info(void){return &platform;}
void eg_memory_snapshot(eg_memory_info_t *m){++heap_reads;*m=(eg_memory_info_t){.internal={100,80,60,50}};}
bool eg_config_writable(const eg_config_state_t *c){return c->status==EG_CONFIG_LOADED;}
esp_err_t eg_time_native_set(uint64_t epoch){++sets;if(fail_set)return ESP_FAIL;wall=epoch;return ESP_OK;}
esp_err_t eg_time_native_get(uint64_t *epoch){++gets;if(fail_get)return ESP_FAIL;*epoch=wall;return ESP_OK;}
esp_err_t eg_ds3231_read(eg_ds3231_t *rtc,eg_utc_t *utc)
{(void)rtc;if(source_fail)return ESP_FAIL;*utc=(eg_utc_t){.year=2024,.month=2,.day=29};return ESP_OK;}
esp_err_t eg_gnss_snapshot(const eg_gnss_t *g,uint64_t stamp,eg_gnss_fix_t *f)
{(void)g;if(source_fail)return ESP_FAIL;*f=(eg_gnss_fix_t){.valid=true,.sampled_us=stamp-500000,
 .utc={.year=2040,.month=1,.day=1,.millisecond=250}};return ESP_OK;}
static uint64_t le(const uint8_t *p,unsigned n)
{uint64_t v=0;for(unsigned i=0;i<n;++i)v|=(uint64_t)p[i]<<(8*i);return v;}
static void put64(uint8_t *p,uint64_t v){for(unsigned i=0;i<8;++i)p[i]=(uint8_t)(v>>(56-8*i));}
static uint8_t reply[49];static int reply_len;static unsigned opened,closed,sent;
static bool ready=true,fail_close;static uint32_t generation=2;
esp_err_t eg_net_route(const eg_network_t *net,uint8_t *p,uint8_t *o)
{(void)net;*p=*o=ready?0:EG_NET_NONE;return ESP_OK;}
esp_err_t eg_net_status(const eg_network_t *net,unsigned kind,eg_net_status_t *s)
{(void)net;*s=(eg_net_status_t){.kind=(uint8_t)kind,.state=EG_NET_IP,.generation=generation};s->ip.ip.addr=0x0100000a;return ESP_OK;}
uint32_t esp_random(void){return 0x12345678;}
int lwip_socket(int domain,int kind,int proto){assert(domain==AF_INET&&kind==SOCK_DGRAM&&proto==IPPROTO_UDP);++opened;return 3;}
int lwip_fcntl(int fd,int cmd,int val){assert(fd==3&&cmd==F_SETFL&&val==O_NONBLOCK);return 0;}
int lwip_bind(int fd,const struct sockaddr *addr,unsigned n)
{assert(fd==3&&n==sizeof(struct sockaddr_in)&&((const struct sockaddr_in *)addr)->sin_addr.s_addr==0x0100000a);return 0;}
int lwip_connect(int fd,const struct sockaddr *addr,unsigned n)
{assert(fd==3&&n==sizeof(struct sockaddr_in)&&((const struct sockaddr_in *)addr)->sin_port==htons(123));return 0;}
int lwip_send(int fd,const void *buf,size_t n,int flags)
{assert(fd==3&&n==48&&!flags&&((const uint8_t *)buf)[0]==0x23);++sent;memcpy(reply+24,(const uint8_t *)buf+40,8);return 48;}
int lwip_recv(int fd,void *buf,size_t n,int flags)
{assert(fd==3&&n==49&&!flags);if(!reply_len){errno=EAGAIN;return -1;}memcpy(buf,reply,(size_t)reply_len);return reply_len;}
int lwip_close(int fd){assert(fd==3);if(fail_close)return -1;++closed;return 0;}
int main(void)
{
    eg_management_value_t v;uint8_t arg=0;
    assert(!eg_system_identity(NULL,&arg,1,&v)&&v.length==10&&!memcmp(v.bytes,"ESPGeneric",10));
    arg=7;assert(eg_system_identity(NULL,&arg,1,&v)==ESP_ERR_INVALID_ARG);
    assert(!eg_system_health(NULL,NULL,0,&v)&&v.length==48&&heap_reads==1);
    assert(le(v.bytes,8)==now&&v.bytes[12]==4&&le(v.bytes+16,4)==100&&le(v.bytes+32,4)==0);
    eg_lifecycle_t lc={.valid=true,.mode=EG_BOOT_DEGRADED,.count=3};
    lc.states[2]=EG_MANAGER_ACTIVE;lc.states[5]=EG_MANAGER_CLEANUP_FAILED;lc.errors[5]=ESP_FAIL;lc.states[7]=EG_MANAGER_RETAINED;
    eg_resources_t res={.count=2};eg_event_bus_t ev={.count=1,.dropped=9};
    eg_config_state_t config={.status=EG_CONFIG_LOADED};
    eg_system_diagnostic_sources_t d={&lc,&res,&ev,&config};
    assert(!eg_system_diagnostics(&d,NULL,0,&v)&&v.length==30&&v.bytes[2]==2&&le(v.bytes+4,4)==9);
    assert(le(v.bytes+12,4)==4&&le(v.bytes+16,4)==32&&le(v.bytes+24,4)==160&&v.bytes[29]);
    arg=5;assert(!eg_system_manager_diagnostic(&d,&arg,1,&v)&&v.length==6&&v.bytes[1]==EG_MANAGER_CLEANUP_FAILED&&le(v.bytes+2,4)==UINT32_MAX);
    arg=EG_MANAGER_LIMIT;assert(eg_system_manager_diagnostic(&d,&arg,1,&v)==ESP_ERR_INVALID_ARG);
    eg_time_t t={0};eg_time_status_t stat;eg_time_sample_t sample;
    assert(!eg_time_init(&t)&&!sets);
    assert(!eg_time_status(&t,now,&stat)&&!stat.valid&&!gets);
    sample=(eg_time_sample_t){.source=EG_TIME_MANUAL,.epoch_us=EG_TIME_MIN_US-1,.sampled_us=now};
    assert(eg_time_accept(&t,&sample,now)==ESP_ERR_INVALID_ARG&&!sets);
    sample.epoch_us=EG_TIME_MIN_US;sample.sampled_us=now+1;
    assert(eg_time_accept(&t,&sample,now)==ESP_ERR_INVALID_ARG&&!sets);
    sample.sampled_us=now;assert(!eg_time_accept(&t,&sample,now)&&sets==1&&wall==EG_TIME_MIN_US);
    now+=1000;wall+=1000;
    assert(!eg_time_status(&t,now,&stat)&&stat.valid&&stat.source==EG_TIME_MANUAL&&stat.age_us==1000);
    wall+=3000000;assert(!eg_time_status(&t,now,&stat)&&!stat.valid);
    assert(!eg_time_rtc_observe(NULL,&sample)&&sample.source==EG_TIME_RTC&&sample.epoch_us==UINT64_C(1709164800000000));
    assert(!eg_time_accept(&t,&sample,now)&&wall==sample.epoch_us);
    assert(!eg_time_gnss_observe(NULL,&sample)&&sample.source==EG_TIME_GNSS&&sample.epoch_us==UINT64_C(2208988800250000));
    assert(!eg_time_accept(&t,&sample,now)&&wall==sample.epoch_us+500000);
    sample.sampled_us=now-EG_TIME_SAMPLE_MAX_AGE_US-1;
    assert(eg_time_accept(&t,&sample,now)==ESP_ERR_INVALID_ARG);
    source_fail=true;assert(eg_time_rtc_observe(NULL,&sample)==ESP_FAIL&&!sample.source);
    assert(eg_time_gnss_observe(NULL,&sample)==ESP_FAIL&&!sample.source);source_fail=false;
    assert(!eg_time_management_status(&t,NULL,0,&v)&&v.length==18&&v.bytes[17]);
    fail_get=true;assert(eg_time_status(&t,now,&stat)==ESP_FAIL&&!stat.valid);fail_get=false;
    fail_set=true;sample=(eg_time_sample_t){.epoch_us=EG_TIME_MIN_US,.sampled_us=now,.source=EG_TIME_MANUAL};
    assert(eg_time_accept(&t,&sample,now)==ESP_FAIL&&!t.valid);fail_set=false;
    eg_time_shutdown(&t);assert(!eg_time_init(&t)&&!eg_time_status(&t,now,&stat)&&!stat.valid);
    uint8_t manual[8];
    for(unsigned i=0;i<8;++i)manual[i]=(uint8_t)(EG_TIME_MIN_US>>(8*i));
    assert(!eg_time_management_set(&t,manual,8,&v)&&!v.length&&wall==EG_TIME_MIN_US);
    assert(eg_time_management_set(&t,manual,7,&v)==ESP_ERR_INVALID_ARG);
    eg_sntp_query_t q={0};eg_network_t net={0};
    ready=false;assert(eg_sntp_start(&q,&net,0x0200000a,now)==ESP_ERR_INVALID_STATE&&!opened);ready=true;
    assert(!eg_sntp_start(&q,&net,0x0200000a,now)&&opened==1&&sent==1);
    assert(eg_sntp_poll(&q,now,&sample)==ESP_ERR_NOT_FOUND&&q.active&&!sample.source);
    reply[0]=0x24;reply[1]=1;
    /* 2040-01-01 NTP era 1, same receive/transmit. */
    uint64_t stamp=((UINT64_C(2208988800)+UINT64_C(2208988800))&UINT32_MAX)<<32;
    put64(reply+32,stamp);put64(reply+40,stamp);reply_len=48;
    assert(eg_sntp_decode(reply,49,q.nonce,now,&sample)==ESP_ERR_INVALID_ARG&&!sample.source);
    reply[0]=0xe4;assert(eg_sntp_decode(reply,48,q.nonce,now,&sample)==ESP_ERR_INVALID_RESPONSE);
    reply[0]=0x24;reply[1]=0;assert(eg_sntp_decode(reply,48,q.nonce,now,&sample)==ESP_ERR_INVALID_RESPONSE);
    reply[1]=1;
    unsigned oldsets=sets;
    assert(!eg_sntp_poll(&q,now,&sample)&&!q.active&&closed==1&&sets==oldsets);
    assert(sample.source==EG_TIME_SNTP&&sample.epoch_us==UINT64_C(2208988800000000));
    assert(!eg_time_accept(&t,&sample,now)&&sets==oldsets+1);
    assert(!eg_sntp_start(&q,&net,0x0200000a,now));reply[24]^=1;
    assert(eg_sntp_poll(&q,now,&sample)==ESP_ERR_INVALID_RESPONSE&&!q.active&&!sample.source);
    assert(!eg_sntp_start(&q,&net,0x0200000a,now));++generation;
    assert(eg_sntp_poll(&q,now,&sample)==ESP_ERR_INVALID_STATE&&!q.active);
    assert(!eg_sntp_start(&q,&net,0x0200000a,now));
    assert(eg_sntp_poll(&q,now+EG_TIME_SAMPLE_MAX_AGE_US,&sample)==ESP_ERR_TIMEOUT&&!q.active);
    assert(!eg_sntp_start(&q,&net,0x0200000a,now));fail_close=true;
    assert(eg_sntp_cancel(&q)==ESP_FAIL&&q.quarantined&&q.active);
    assert(eg_sntp_start(&q,&net,0x0200000a,now)==ESP_ERR_INVALID_STATE);
    return 0;
}
