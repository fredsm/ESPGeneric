#include "eg_ota.h"
#include "eg_ota_crypto.h"
#include <string.h>

static uint16_t u16(const uint8_t *p)
{return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t u32(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}

/* Exactly three bounded decimal fields. No leading zero, suffix,
 * overflow, unterminated description, or alternate representation. */
bool eg_ota_version_parse(const char *v,size_t capacity,uint16_t out[3])
{
    if(!v||!out||!capacity)return false;
    size_t i=0;
    for(unsigned n=0;n<3;++n){
        uint32_t x=0;
        if(i>=capacity||v[i]<'0'||v[i]>'9')return false;
        if(v[i]=='0'&&i+1<capacity&&v[i+1]>='0'&&v[i+1]<='9')return false;
        do{
            x=x*10u+(unsigned)(v[i++]-'0');
            if(x>UINT16_MAX)return false;
        }while(i<capacity&&v[i]>='0'&&v[i]<='9');
        out[n]=(uint16_t)x;
        if(i>=capacity||v[i++]!=(n==2?'\0':'.'))return false;
    }
    return true;
}
static bool newer(const uint16_t v[3],const uint16_t current[3])
{
    for(unsigned i=0;i<3;++i)if(v[i]!=current[i])return v[i]>current[i];
    return false;
}
esp_err_t eg_ota_manifest_check(const eg_ota_t *ota,const uint8_t *p,size_t n,eg_ota_manifest_info_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_ota_manifest_info_t){0};
    if(!p||n!=EG_OTA_MANIFEST_BYTES)return ESP_ERR_INVALID_SIZE;
    /* EGU1 / schema / layout / algorithm / flags / image bytes /
     * major-minor-patch / reserved / compatibility digest / payload digest /
     * fixed 64-byte ECDSA r||s. All numeric fields little endian. */
    if(memcmp(p,"EGU1",4)||p[4]!=1||p[5]!=EG_OTA_LAYOUT_VERSION||p[6]!=1||p[7]||p[18]||p[19])
        return ESP_ERR_INVALID_VERSION;
    eg_ota_manifest_info_t candidate={0};
    candidate.candidate.layout_version=p[5];
    candidate.candidate.image_bytes=u32(p+8);
    for(unsigned i=0;i<3;++i)candidate.version[i]=u16(p+12+2*i);
    static const char hex[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i){
        candidate.candidate.compatibility[2*i]=hex[p[20+i]>>4];
        candidate.candidate.compatibility[2*i+1]=hex[p[20+i]&15];
    }
    memcpy(candidate.sha256,p+52,32);
    esp_err_t err=eg_ota_compatible(ota,&candidate.candidate);
    if(err)return err;
    if(candidate.candidate.image_bytes<64||candidate.candidate.image_bytes%EG_OTA_WRITE_ALIGNMENT)return ESP_ERR_INVALID_SIZE;
    uint16_t current[3];
    if(!eg_ota_version_parse(eg_ota_identity().version,32,current)||!newer(candidate.version,current))
        return ESP_ERR_INVALID_VERSION;
    err=eg_ota_verify_signature(p,EG_OTA_MANIFEST_SIGNED_BYTES,p+EG_OTA_MANIFEST_SIGNED_BYTES);
    if(err)return err;
    *out=candidate;return ESP_OK;
}
