/* Synthetic desktop storage and Ed25519 test trust root. Never linked on device. */
#include "cards.h"
#include <openssl/evp.h>
#include <errno.h>
static eg_inspector_t inspector;
static eg_managers_t managers;
static eg_addons_t addons;
static eg_tool_prefs_t preferences;
static bool persist,write_fault,corrupt;
static unsigned quota=512;
static const char *card_file;
static struct {uint8_t bytes[320]; size_t n;} records[MG_COUNT+2];

static bool verify_card(const mg_card_t *c)
{
    EVP_PKEY *pk=EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,NULL,signer,sizeof(signer));
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    bool ok=pk && ctx && EVP_DigestVerifyInit(ctx,NULL,NULL,NULL,pk)==1 &&
        EVP_DigestVerify(ctx,c->signature,64,(const unsigned char *)c,32)==1;
    EVP_MD_CTX_free(ctx);EVP_PKEY_free(pk);
    return ok;
}
static bool candidate_card(mg_card_t *c)
{
    if(card_file){
        FILE *f=fopen(card_file,"rb");
        if(!f)return false;
        bool ok=fread(c,1,sizeof(*c),f)==sizeof(*c) && fgetc(f)==EOF && !ferror(f);
        fclose(f);return ok;
    }
    memcpy(c,samples[managers.live.package.active.version==1],sizeof(*c));
    if(corrupt)c->text[0]^=1;
    return true;
}
static bool allow_write(unsigned k,size_t n){(void)k;return n<=quota && !device.pressure;}
static esp_err_t storage(unsigned k,bool write,void *p,size_t n)
{
    if(k>MG_COUNT+1 || n>sizeof(records[0].bytes))return ESP_ERR_INVALID_SIZE;
    if(k==MG_EXPORT){
        esp_err_t e=eg_inspector_exchange(&inspector,write,p,n);
        /* Retain the Phase 15 converter as a read-only SD slot 1 fallback. */
        if(!persist || write || !media || !inspector.exchange || inspector.slot || e!=ESP_ERR_NOT_FOUND)return e;
    }
    if(!persist){
        if(write){
            if(write_fault)return ESP_FAIL;
            memcpy(records[k].bytes,p,n);records[k].n=n;
        }else{
            if(!records[k].n)return ESP_ERR_NOT_FOUND;
            if(records[k].n!=n)return ESP_ERR_INVALID_SIZE;
            memcpy(p,records[k].bytes,n);
        }
        return ESP_OK;
    }
    char name[48],tmp[56];
    snprintf(name,sizeof(name),"eg-preview-%u.bin",k);
    snprintf(tmp,sizeof(tmp),"%s.tmp",name);
    FILE *f=fopen(write?tmp:name,write?"wb":"rb");
    if(!f)return !write && errno==ENOENT?ESP_ERR_NOT_FOUND:ESP_FAIL;
    bool ok=write?(fwrite(p,1,write_fault?n/2:n,f)==n):
        (fread(p,1,n,f)==n && fgetc(f)==EOF && !ferror(f));
    if(fclose(f) || !ok)return ESP_FAIL;
    if(!write)return ESP_OK;
#ifdef _WIN32
    return MoveFileExA(tmp,name,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)?ESP_OK:ESP_FAIL;
#else
    return rename(tmp,name)?ESP_FAIL:ESP_OK;
#endif
}
static esp_err_t apply_setting(unsigned k,const mg_state_t *v)
{
    if(k==MG_DISPLAY){
        device.value[SH_LIGHT]=v->display.brightness;
        device.value[SH_TIMEOUT]=v->display.timeout;
    }else if(k==MG_POWER)device.value[SH_POWER]=v->saving;
    else return ESP_ERR_NOT_SUPPORTED;
    return ESP_OK;
}
static bool policy(void *ctx,uint16_t id){(void)ctx;return eg_managers_allowed(&managers,id);}
static void load_managers(void)
{
    eg_managers_init(&managers,&addons,(mg_adapter_t){.store=storage,.apply=apply_setting,
        .verify=verify_card,.candidate=candidate_card,.grant=allow_write,
        .board=psram>8?"P4 simulation":"S3 simulation",.target=psram>8?2:1});
    device.manager=&managers;
    mg_display_t d;
    if(storage(MG_DISPLAY,false,&d,sizeof(d))==ESP_OK)apply_setting(MG_DISPLAY,&managers.live);
    apply_setting(MG_POWER,&managers.live);
}
