/* Optional local handoff from gps_bridge.py. TLS and blocking I/O stay
 * outside the UI process. Missing updates expire via the GPS service. */
#include <openssl/crypto.h>
#include <openssl/hmac.h>
#include <time.h>
static const char *snapshot_path;
static unsigned char snapshot_key[32];
static bool snapshot_configure(const char *path,const char *hex)
{
    if(!path || !*path || !hex || strlen(hex)!=64 ||
       strspn(hex,"0123456789abcdefABCDEF")!=64)return false;
    for(unsigned i=0;i<32;i++){
        char pair[]={hex[i*2],hex[i*2+1],0};
        snapshot_key[i]=(unsigned char)strtoul(pair,NULL,16);
    }
    snapshot_path=path;return true;
}
static bool snapshot_accept(const unsigned char *packet,size_t size,const eg_utc_t *utc,uint64_t t)
{
    unsigned char mac[EVP_MAX_MD_SIZE];unsigned n=0;
    if(size<=32 || size>416 || !HMAC(EVP_sha256(),snapshot_key,32,packet+32,size-32,mac,&n) ||
       n!=32 || CRYPTO_memcmp(mac,packet,32)){
        eg_gps.rejected++;return false;
    }
    return eg_gps_external_feed(true,packet[32]=='$',(const char *)packet+32,size-32,utc,t);
}
static uint64_t system_utc_us(uint64_t t)
{
    (void)t;
    time_t seconds=time(NULL);
    return seconds>0?(uint64_t)seconds*1000000:0;
}
static void snapshot_fetch(uint64_t t)
{
    static uint64_t next;
    static unsigned char prior[32];
    if(t<next)return;
    next=t+250000;
    FILE *f=fopen(snapshot_path,"rb");
    if(!f)return;
    unsigned char packet[417];
    size_t size=fread(packet,1,sizeof packet,f);
    bool ok=!ferror(f);
    fclose(f);
    if(!ok || (size>=32 && eg_gps.remote.valid && !memcmp(prior,packet,32)))return;
    time_t wall=time(NULL);
    struct tm *u=gmtime(&wall);
    if(!u)return;
    eg_utc_t utc={.year=u->tm_year+1900,.month=u->tm_mon+1,.day=u->tm_mday,
                  .hour=u->tm_hour,.minute=u->tm_min,.second=u->tm_sec};
    if(snapshot_accept(packet,size,&utc,t))memcpy(prior,packet,32);
}
