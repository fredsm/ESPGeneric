#include "recovery_policy.h"
#include <string.h>
#define EG_REC_MAX_BYTES 0x300000u
static uint16_t u16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t u32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
bool eg_rec_version(const char *s,size_t n,uint16_t out[3])
{
    if(!s||!n||!out)return false;
    size_t i=0;
    for(unsigned k=0;k<3;k++){
        unsigned v=0;
        if(i>=n||s[i]<'0'||s[i]>'9'||(s[i]=='0'&&i+1<n&&s[i+1]>='0'&&s[i+1]<='9'))return false;
        do{v=v*10u+(unsigned)(s[i++]-'0');if(v>65535)return false;}while(i<n&&s[i]>='0'&&s[i]<='9');
        out[k]=(uint16_t)v;
        if(i>=n||s[i++]!=(k==2?'\0':'.'))return false;
    }
    return true;
}
bool eg_rec_parse(const uint8_t *m,size_t n,const uint8_t compatibility[32],eg_rec_info_t *out)
{
    if(!m||!out||!compatibility||n!=EG_REC_MANIFEST_BYTES||memcmp(m,"EGU1",4)||
       m[4]!=1||m[5]!=2||m[6]!=1||m[7]||m[18]||m[19]||memcmp(m+20,compatibility,32))return false;
    uint32_t bytes=u32(m+8);
    if(bytes<80||bytes>EG_REC_MAX_BYTES||bytes%16)return false;
    *out=(eg_rec_info_t){.bytes=bytes,.version={u16(m+12),u16(m+14),u16(m+16)}};
    return true;
}
static int compare(const uint16_t a[3],const uint16_t b[3])
{
    for(unsigned i=0;i<3;i++){if(a[i]!=b[i])return a[i]>b[i]?1:-1;}
    return 0;
}
bool eg_rec_admit(const uint8_t *candidate,const eg_rec_info_t *info,
                  const uint16_t minimum[3],const uint8_t *checkpoint)
{
    if(!candidate||!info||!minimum||compare(info->version,minimum)<0)return false;
    if(!checkpoint)return true; /* Initial provisioning may install the baseline. */
    uint16_t prior[3]={u16(checkpoint+12),u16(checkpoint+14),u16(checkpoint+16)};
    int c=compare(info->version,prior);
    /* Same-release retry is only for the exact authenticated identity/hash. */
    return c>0||(c==0&&!memcmp(candidate,checkpoint,EG_REC_SIGNED_BYTES));
}

bool eg_rec_exact(const uint8_t *a,const uint8_t *b)
{
    return a&&b&&!memcmp(a,b,EG_REC_SIGNED_BYTES);
}
bool eg_rec_restore_admit(const uint8_t *candidate,const eg_rec_info_t *info,
                         const uint16_t minimum[3],const eg_rec_checkpoint_t *state,size_t len)
{
    if(!state||len!=sizeof(*state)||!candidate||!info||!minimum||
       !eg_rec_exact(candidate,state->previous)||compare(info->version,minimum)<0)return false;
    uint16_t high[3]={u16(state->current+12),u16(state->current+14),u16(state->current+16)};
    return compare(info->version,high)<0;
}
