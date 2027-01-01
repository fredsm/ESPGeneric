/* Bounded subset of Callisto gps_external_protocol.h, version 1.
 * The transport authenticates the peer and supplies trusted UTC. */
static const char *skip_space(const char *p)
{
    while(*p==' '||*p=='\n'||*p=='\r'||*p=='\t')p++;
    return p;
}
static int64_t epoch(const eg_utc_t *t)
{
    static const unsigned before[]={0,31,59,90,120,151,181,212,243,273,304,334};
    int years=t->year-2000;
    int days=years*365+(years+3)/4+before[t->month-1]+(t->month>2 && !(years%4))+t->day-1;
    return (int64_t)days*86400+ms_day(t)/1000;
}
static bool timestamp(const char *v,eg_utc_t *t)
{
    if(strlen(v)!=22 || v[0]!='"' || v[21]!='"' || v[20]!='Z' || v[11]!='T' ||
       v[5]!='-' || v[8]!='-' || v[14]!=':' || v[17]!=':' || v[1]!='2'||v[2]!='0')return false;
    char d[]={v[9],v[10],v[6],v[7],v[3],v[4],0};
    char c[]={v[12],v[13],v[15],v[16],v[18],v[19],0};
    return clock_time(c,t) && date(d,t);
}
bool eg_gps_external_json(const char *data,size_t length,const eg_utc_t *clock,uint64_t now)
{
    eg_gps_t *g=&eg_gps;
    if(!g->clients || !g->mode || !data || length>384 || memchr(data,0,length) || !eg_utc_valid(clock))return false;
    char text[385];memcpy(text,data,length);text[length]=0;
    const char *p=skip_space(text);
    if(*p++!='{')return false;
    eg_gnss_fix_t fix={.valid=true,.sampled_us=now};
    unsigned fields=0;int64_t accuracy=0;
    static const char *const keys[]={"version","valid","latitude","longitude","accuracy_m","timestamp",
        "altitude_m","speed_mps","heading_deg"};
    for(;;){
        p=skip_space(p);
        if(*p++!='"')return false;
        const char *q=strchr(p,'"');if(!q)return false;
        unsigned k=0;
        while(k<9 && (strlen(keys[k])!=(size_t)(q-p) || memcmp(keys[k],p,q-p)))k++;
        if(k==9 || (fields&(1u<<k)))return false;
        fields|=1u<<k;p=skip_space(q+1);
        if(*p++!=':')return false;
        p=skip_space(p);q=p+strcspn(p,",} \t\r\n");
        char v[32];
        if(q==p || (size_t)(q-p)>=sizeof(v))return false;
        memcpy(v,p,q-p);v[q-p]=0;
        int64_t n=0;
        switch(k){
        case 0:if(strcmp(v,"1"))return false;break;
        case 1:if(strcmp(v,"true"))return false;break;
        case 2:if(!decimal(v,7,true,900000000,&n))return false;fix.latitude_e7=n;break;
        case 3:if(!decimal(v,7,true,1800000000,&n))return false;fix.longitude_e7=n;break;
        case 4:if(!decimal(v,2,false,10000,&accuracy)||!accuracy)return false;break;
        case 5:if(!timestamp(v,&fix.utc))return false;break;
        case 6:if(!decimal(v,3,true,99999999,&n))return false;fix.altitude_mm=n;fix.available|=EG_GNSS_ALTITUDE;break;
        case 7:if(!decimal(v,3,false,400000,&n))return false;fix.speed_mmps=n;fix.available|=EG_GNSS_SPEED;break;
        case 8:if(!decimal(v,3,false,359999,&n))return false;fix.heading_mdeg=n;fix.available|=EG_GNSS_HEADING;break;
        }
        p=skip_space(q);
        if(*p=='}')break;
        if(*p++!=',')return false;
    }
    if(*skip_space(p+1) || (fields&63)!=63)return false;
    int64_t age=epoch(clock)-epoch(&fix.utc);
    if(age<0 || age>2 || (g->remote.valid && epoch(&fix.utc)<=epoch(&g->remote.utc)))return false;
    g->remote=fix;g->remote_error=(unsigned)accuracy;
    g->remote_until=now+(2-age)*1000000;
    return true;
}
