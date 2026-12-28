#include "eg_gnss.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_gnss_t)<=256,"GNSS context budget");
#endif
static bool digit(char c){return c>='0'&&c<='9';}
static int hex(char c){return digit(c)?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;}
/* Bounded fixed point; reject malformed signs, exponent, excess precision
 * and oversized values before multiplying. */
static bool decimal(const char *p,unsigned precision,bool signed_value,int64_t limit,int64_t *out)
{
    bool neg=*p=='-';if(neg){if(!signed_value)return false;++p;}
    if(!digit(*p))return false;
    int64_t n=0,scale=1;
    while(digit(*p)){if(n> (limit-(*p-'0'))/10)return false;n=n*10+(*p++-'0');}
    unsigned frac=0;
    if(*p=='.'){
        ++p;if(!digit(*p))return false;
        while(digit(*p)){
            if(frac==precision || n>(limit-(*p-'0'))/10)return false;
            n=n*10+(*p++-'0');++frac;
        }
    }
    if(*p)return false;
    for(;frac<precision;++frac)scale*=10;
    if(n>limit/scale)return false;
    *out=neg?-n*scale:n*scale;return true;
}
static bool clock_time(const char *p,eg_utc_t *t)
{
    if(strlen(p)<6)return false;
    for(unsigned i=0;i<6;++i)if(!digit(p[i]))return false;
    t->hour=(uint8_t)((p[0]-'0')*10+p[1]-'0');
    t->minute=(uint8_t)((p[2]-'0')*10+p[3]-'0');
    t->second=(uint8_t)((p[4]-'0')*10+p[5]-'0');
    t->millisecond=0;
    p+=6;
    if(*p){
        if(*p++!='.'||!digit(*p))return false;
        unsigned places=0;while(digit(*p)){
            /* More decimal digits are truncated, not rounded into another second. */
            if(places<3)t->millisecond=(uint16_t)(t->millisecond*10+(*p-'0'));
            ++places;++p;
        }
        if(*p)return false;
        while(places<3){t->millisecond*=10;++places;}
    }
    return t->hour<24&&t->minute<60&&t->second<60;
}
static bool date(const char *p,eg_utc_t *t)
{
    if(strlen(p)!=6)return false;
    for(unsigned i=0;i<6;++i)if(!digit(p[i]))return false;
    t->day=(uint8_t)((p[0]-'0')*10+p[1]-'0');
    t->month=(uint8_t)((p[2]-'0')*10+p[3]-'0');
    t->year=(uint16_t)(2000+(p[4]-'0')*10+p[5]-'0');
    return eg_utc_valid(t);
}
static uint32_t ms_day(const eg_utc_t *t)
{return ((uint32_t)t->hour*3600u+(uint32_t)t->minute*60u+t->second)*1000u+t->millisecond;}
static bool coord(const char *p,const char *hemi,bool lon,int32_t *out)
{
    unsigned degree_digits=lon?3u:2u;
    if(strlen(p)<degree_digits+2u||!hemi[0]||hemi[1])return false;
    if(lon?(hemi[0]!='E'&&hemi[0]!='W'):(hemi[0]!='N'&&hemi[0]!='S'))return false;
    unsigned deg=0;
    for(unsigned i=0;i<degree_digits;++i){if(!digit(*p))return false;deg=deg*10u+(unsigned)(*p++-'0');}
    if(!digit(p[0])||!digit(p[1])||(p[2]&&p[2]!='.'))return false;
    int64_t min=0;
    if(!decimal(p,7,false,599999999,&min))return false;
    unsigned max=lon?180u:90u;
    if(deg>max||(deg==max&&min))return false;
    int32_t v=(int32_t)((int64_t)deg*10000000+(min+30)/60);
    *out=(hemi[0]=='W'||hemi[0]=='S')?-v:v;return true;
}
static void invalidate(eg_gnss_t *s)
{s->fix=(eg_gnss_fix_t){0};s->gga=(eg_gnss_gga_t){0};}
static bool same_time(const eg_utc_t *a,const eg_utc_t *b)
{return a->year==b->year&&a->month==b->month&&a->day==b->day&&ms_day(a)==ms_day(b);}
static void rmc(eg_gnss_t *s,char **f,size_t n,uint64_t now)
{
    eg_gnss_fix_t v={0};int64_t number=0;
    if(n<10||strcmp(f[2],"A")||!clock_time(f[1],&v.utc)||!date(f[9],&v.utc)||
       !coord(f[3],f[4],false,&v.latitude_e7)||!coord(f[5],f[6],true,&v.longitude_e7))
        {invalidate(s);return;}
    /* Optional FAA mode: do not promote estimated, manual or simulated fixes. */
    if(n>12&&f[12][0]&&(f[12][1]||!strchr("ADFRP",f[12][0]))){invalidate(s);return;}
    if(f[7][0]){
        if(!decimal(f[7],3,false,2000000,&number)){invalidate(s);return;}
        v.speed_mmps=(int32_t)((number*514444+500000)/1000000);v.available|=EG_GNSS_SPEED;
    }
    if(f[8][0]){
        if(!decimal(f[8],3,false,359999,&number)){invalidate(s);return;}
        v.heading_mdeg=(int32_t)number;v.available|=EG_GNSS_HEADING;
    }
    v.sampled_us=now;v.valid=true;
    /* Duplicate epoch must not extend freshness. */
    if(s->fix.valid&&same_time(&s->fix.utc,&v.utc)){
        if(s->fix.latitude_e7!=v.latitude_e7||s->fix.longitude_e7!=v.longitude_e7)invalidate(s);
        return;
    }
    s->fix=v;
}
static void gga(eg_gnss_t *s,char **f,size_t n,uint64_t now)
{
    eg_gnss_gga_t v={0};eg_utc_t time={0};int64_t sat=0,alt=0;
    if(n<11||!clock_time(f[1],&time)||strlen(f[6])!=1||f[6][0]<'1'||f[6][0]>'5'||
       !coord(f[2],f[3],false,&v.latitude_e7)||!coord(f[4],f[5],true,&v.longitude_e7)||
       !decimal(f[7],0,false,99,&sat)||sat==0){invalidate(s);return;}
    v.available=EG_GNSS_SATELLITES;
    if(f[9][0]){
        if(strcmp(f[10],"M")||!decimal(f[9],3,true,100000000,&alt)||alt< -12000000){invalidate(s);return;}
        v.altitude_mm=(int32_t)alt;v.available|=EG_GNSS_ALTITUDE;
    }
    v.time_ms=ms_day(&time);v.satellites=(uint8_t)sat;v.quality=(uint8_t)(f[6][0]-'0');
    v.received_us=now;v.valid=true;
    if(s->gga.valid&&s->gga.time_ms==v.time_ms){
        if(s->gga.latitude_e7!=v.latitude_e7||s->gga.longitude_e7!=v.longitude_e7)s->gga.valid=false;
        return;
    }
    s->gga=v;
}
static void sentence(eg_gnss_t *s,uint64_t now)
{
    char *p=s->line;
    char *star=strchr(p,'*');
    if(!star||strlen(star)!=3)return;
    int a=hex(star[1]),b=hex(star[2]);if(a<0||b<0)return;
    uint8_t sum=0;for(char *c=p; c<star;++c)sum^=(uint8_t)*c;
    if(sum!=(uint8_t)(a*16+b))return;
    *star=0;
    char *fields[20];size_t n=1;fields[0]=p;
    for(;*p;++p)if(*p==','){
        if(n==sizeof(fields)/sizeof(fields[0]))return;
        *p=0;fields[n++]=p+1;
    }
    const char *tag=fields[0];
    if(strlen(tag)!=5||tag[0]<'A'||tag[0]>'Z'||tag[1]<'A'||tag[1]>'Z')return;
    if(!strcmp(tag+2,"RMC"))rmc(s,fields,n,now);
    else if(!strcmp(tag+2,"GGA"))gga(s,fields,n,now);
}
static void consume(eg_gnss_t *s,uint8_t byte,uint64_t now)
{
    if(byte=='$'){s->length=1;s->line[0]=0;return;}
    if(!s->length)return;
    if(byte=='\r'||byte=='\n'){
        s->line[s->length-1]=0;sentence(s,now);s->length=0;return;
    }
    if(byte<32||byte>126||s->length>=sizeof(s->line)){s->length=0;return;}
    s->line[s->length++-1]=(char)byte;
}
esp_err_t eg_gnss_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_gnss_t *s=context;
    if(!s||!s->resources||!d||!d->peripheral||d->kind!=EG_BOARD_UART||
       eg_board_find_device(d->id)!=d||strcmp(d->driver,"gnss-nmea"))return ESP_ERR_INVALID_ARG;
    size_t count;const eg_board_interface_t *i=eg_board_interfaces(&count);
    if(!i||d->interface_index>=count)return ESP_ERR_INVALID_ARG;
    i+=d->interface_index;
    if(i->kind!=EG_BOARD_UART||i->pins.uart.tx!=EG_BOARD_NO_PIN||i->pins.uart.rx==EG_BOARD_NO_PIN||
       i->rate<4800||i->rate>115200)return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_uart_open(&s->uart,s->resources,owner,d->id,"gnss-nmea");
    if(!e){invalidate(s);s->length=0;s->polled=false;s->draining=true;}
    return e;
}
esp_err_t eg_gnss_poll(eg_gnss_t *s,uint64_t now)
{
    if(!s||s->uart.driver.state!=EG_DRIVER_ACTIVE)return ESP_ERR_INVALID_STATE;
    if(s->polled&&now<s->last_poll){invalidate(s);s->length=0;s->draining=true;return ESP_ERR_INVALID_ARG;}
    if(!s->polled||now-s->last_poll>EG_GNSS_POLL_MAX_GAP_US){invalidate(s);s->length=0;s->draining=true;}
    s->polled=true;s->last_poll=now;
    uint8_t bytes[EG_UART_MAX_TRANSFER];size_t received=0;
    esp_err_t e=eg_uart_read(&s->uart,bytes,sizeof(bytes),&received,0);
    if(e&&e!=ESP_ERR_TIMEOUT){invalidate(s);s->length=0;s->draining=true;return e;}
    /* A full chunk may be an old backlog. Discard until a short/empty
     * nonblocking read establishes that the ring has caught up. */
    if(received==sizeof(bytes)){invalidate(s);s->length=0;s->draining=true;return ESP_OK;}
    if(s->draining){s->draining=false;return ESP_OK;}
    for(size_t i=0;i<received;++i)consume(s,bytes[i],now);
    return ESP_OK;
}
esp_err_t eg_gnss_snapshot(const eg_gnss_t *s,uint64_t now,eg_gnss_fix_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_gnss_fix_t){0};
    if(!s||s->uart.driver.state!=EG_DRIVER_ACTIVE)return ESP_ERR_INVALID_STATE;
    if(!s->polled||now<s->last_poll||now-s->last_poll>EG_GNSS_POLL_MAX_GAP_US||
       !s->fix.valid||now<s->fix.sampled_us||now-s->fix.sampled_us>EG_GNSS_MAX_AGE_US)return ESP_ERR_NOT_FOUND;
    *out=s->fix;const eg_gnss_gga_t *g=&s->gga;
    /* Merge only the same UTC millisecond and compatible coordinates.
     * Absolute differences are widened before subtracting. */
    int64_t lat=(int64_t)out->latitude_e7-g->latitude_e7,lon=(int64_t)out->longitude_e7-g->longitude_e7;
    uint64_t age=out->sampled_us>g->received_us?out->sampled_us-g->received_us:g->received_us-out->sampled_us;
    if(g->valid&&now>=g->received_us&&now-g->received_us<=EG_GNSS_MAX_AGE_US&&age<=1000000&&
       g->time_ms==ms_day(&out->utc)&&lat>=-100&&lat<=100&&lon>=-100&&lon<=100){
        out->available|=g->available;out->altitude_mm=g->altitude_mm;out->satellites=g->satellites;out->quality=g->quality;
    }
    return ESP_OK;
}
esp_err_t eg_gnss_close(void *context)
{
    eg_gnss_t *s=context;if(!s)return ESP_OK;
    invalidate(s);s->length=0;s->polled=false;s->draining=true;
    return eg_uart_close(&s->uart);
}
