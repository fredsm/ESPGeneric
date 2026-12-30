#include "eg_firmware_update.h"
#include "eg_ota_https_transport.h"
#include "eg_features_generated.h"
#include "firmware_ca.h"
#ifdef EG_BUILD_HAS_FIRMWARE_SD
#include "eg_firmware_sd.h"
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#ifdef EG_BUILD_HAS_OTA_SINGLE
#include "recovery_policy.h"
#include "eg_ota_crypto.h"
#include "esp_app_desc.h"
#else
#include "eg_ota_https.h"
#endif
#define RELEASE_URL_BYTES (EG_FIRMWARE_URL_MAX+20u)
/* Retain the native download path in unprovisioned CI images as well. */
static const volatile size_t release_ca_size=sizeof(release_ca);
static bool ready(const eg_firmware_update_t *u)
{
    return u&&u->firmware&&u->lifecycle&&u->lifecycle->valid&&u->lifecycle->attempted&&
        u->lifecycle->mode==EG_BOOT_NORMAL&&!u->lifecycle->busy&&
        !(u->lifecycle->events&&u->lifecycle->events->dispatching)&&u->config&&
        !eg_config_safe_requested(u->config);
}
esp_err_t eg_firmware_update_source(const eg_firmware_update_t *u,const char *url)
{
    if(!ready(u))return ESP_ERR_INVALID_STATE;
    if(!url||(*url&&!eg_firmware_update_url_valid(url)))return ESP_ERR_INVALID_ARG;
    return eg_config_firmware_url_write(u->config,url);
}
static esp_err_t endpoints(char manifest[RELEASE_URL_BYTES],char image[RELEASE_URL_BYTES])
{
    char base[EG_FIRMWARE_URL_MAX+1];
    esp_err_t e=eg_config_firmware_url_read(base);if(e)return e;
    if(!eg_firmware_update_url_valid(base))return ESP_ERR_INVALID_STATE;
    size_t n=strlen(base);const char *slash=base[n-1]=='/'?"":"/";
    int m=snprintf(manifest,RELEASE_URL_BYTES,"%s%sfirmware.manifest",base,slash);
    int i=snprintf(image,RELEASE_URL_BYTES,"%s%sfirmware.bin",base,slash);
    return m<0||i<0||(size_t)m>=RELEASE_URL_BYTES||(size_t)i>=RELEASE_URL_BYTES?ESP_ERR_INVALID_SIZE:ESP_OK;
}
static esp_err_t route(const eg_firmware_update_t *u,unsigned *kind)
{
    uint8_t preferred,actual;
    if(!ready(u)||!u->network)return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_net_route(u->network,&preferred,&actual);if(e)return e;
    *kind=actual;return ESP_OK;
}
#ifdef EG_BUILD_HAS_OTA_SINGLE
static bool newer(const uint16_t a[3],const uint16_t b[3])
{
    for(unsigned i=0;i<3;i++)if(a[i]!=b[i])return a[i]>b[i];
    return false;
}
static esp_err_t single_manifest(const uint8_t *wire,eg_firmware_release_t *out)
{
    static const char hex[]=EG_OTA_COMPATIBILITY_ID;
    uint8_t compat[32];uint16_t running[3];
    for(unsigned i=0;i<32;i++){
        char a=hex[i*2],b=hex[i*2+1];
        compat[i]=(uint8_t)(((a<='9'?a-'0':a-'a'+10)<<4)|(b<='9'?b-'0':b-'a'+10));
    }
    eg_rec_info_t info;
    if(!eg_rec_parse(wire,EG_REC_MANIFEST_BYTES,compat,&info)||
       !eg_rec_version(esp_app_get_description()->version,sizeof(esp_app_get_description()->version),running)||
       !newer(info.version,running))return ESP_ERR_INVALID_VERSION;
    esp_err_t e=eg_ota_verify_signature(wire,EG_REC_SIGNED_BYTES,wire+EG_REC_SIGNED_BYTES);if(e)return e;
    /* Read the recovery high-water checkpoint; restored apps must not offer
     * older releases as newer merely because the current app was rolled back. */
    eg_rec_checkpoint_t checkpoint;size_t n=sizeof(checkpoint);
    e=eg_config_firmware_checkpoint_read(&checkpoint,&n);if(e)return e;
    eg_rec_info_t high;
    if((n!=EG_REC_MANIFEST_BYTES&&n!=sizeof(checkpoint))||
       !eg_rec_parse(checkpoint.current,EG_REC_MANIFEST_BYTES,compat,&high)||
       eg_ota_verify_signature(checkpoint.current,EG_REC_SIGNED_BYTES,checkpoint.current+EG_REC_SIGNED_BYTES)||
       !newer(info.version,high.version))return ESP_ERR_INVALID_VERSION;
    if(n==sizeof(checkpoint)){
        const uint16_t floor[3]={0};eg_rec_info_t prior;
        if(!eg_rec_parse(checkpoint.previous,EG_REC_MANIFEST_BYTES,compat,&prior)||
           eg_ota_verify_signature(checkpoint.previous,EG_REC_SIGNED_BYTES,checkpoint.previous+EG_REC_SIGNED_BYTES)||
           !eg_rec_restore_admit(checkpoint.previous,&prior,floor,&checkpoint,n))return ESP_ERR_INVALID_STATE;
    }
    out->image_bytes=info.bytes;memcpy(out->version,info.version,sizeof(out->version));
    memcpy(out->sha256,wire+52,sizeof(out->sha256));return ESP_OK;
}
#endif
esp_err_t eg_firmware_update_discover(const eg_firmware_update_t *u,const char *ca,size_t ca_bytes,
                                      eg_firmware_release_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_firmware_release_t){0};
    if(!ca||!ca_bytes||ca_bytes>EG_OTA_HTTPS_CA_MAX)return ESP_ERR_INVALID_ARG;
    unsigned kind;esp_err_t e=route(u,&kind);if(e)return e;
    eg_firmware_status_t status;
    if(eg_firmware_status(u->firmware,&status)||status.phase!=EG_FW_READY)return ESP_ERR_INVALID_STATE;
    char manifest[RELEASE_URL_BYTES],image[RELEASE_URL_BYTES];
    if((e=endpoints(manifest,image)))return e;
    eg_ota_https_config_t cfg={manifest,image,ca,ca_bytes};
    uint8_t wire[EG_FIRMWARE_MANIFEST_BYTES];
    e=eg_ota_https_fetch_manifest(u->network,kind,u->owner,&cfg,wire);if(e)return e;
#ifdef EG_BUILD_HAS_OTA_SINGLE
    return single_manifest(wire,out);
#else
    eg_ota_manifest_info_t info;
    e=eg_ota_manifest_check(u->firmware->context,wire,sizeof(wire),&info);if(e)return e;
    out->image_bytes=info.candidate.image_bytes;memcpy(out->version,info.version,sizeof(out->version));
    memcpy(out->sha256,info.sha256,sizeof(out->sha256));return ESP_OK;
#endif
}
#ifdef EG_BUILD_HAS_FIRMWARE_SD
typedef struct {
    eg_network_t *network;
    const eg_ota_https_config_t *cfg;
    unsigned kind,owner;
} sd_source_t;
static esp_err_t sd_admit(const uint8_t m[EG_FW_SD_MANIFEST])
{
    eg_firmware_release_t release;
    return single_manifest(m,&release);
}
static esp_err_t sd_stream(void *ctx,uint32_t bytes,uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_sink_t sink,void *sink_ctx)
{
    const sd_source_t *s=ctx;
    return eg_ota_https_stream_image(s->network,s->kind,s->owner,s->cfg,bytes,scratch,sink,sink_ctx);
}
static esp_err_t sd_action(const eg_firmware_update_t *u,bool install,bool download)
{
    if(!ready(u)||!u->sd_storage||u->owner>=EG_STORAGE_NO_OWNER)return ESP_ERR_INVALID_STATE;
    eg_firmware_status_t status;
    if(eg_firmware_status(u->firmware,&status)||status.phase!=EG_FW_READY)return ESP_ERR_INVALID_STATE;
    uint8_t *scratch=malloc(EG_FW_SD_CHUNK);
    if(!scratch)return ESP_ERR_NO_MEM;
    eg_fw_sd_result_t r={0};
    esp_err_t e=ESP_OK;
    if(download){
        unsigned kind=0;char manifest[RELEASE_URL_BYTES],image[RELEASE_URL_BYTES];
        if(release_ca_size<=1)e=ESP_ERR_NOT_SUPPORTED;
        if(!e)e=route(u,&kind);
        if(!e)e=endpoints(manifest,image);
        if(!e){
            eg_ota_https_config_t cfg={manifest,image,(const char *)release_ca,release_ca_size};
            uint8_t wire[EG_FW_SD_MANIFEST];
            e=eg_ota_https_fetch_manifest(u->network,kind,u->owner,&cfg,wire);
            if(!e){
                sd_source_t source={u->network,&cfg,kind,u->owner};
                e=eg_firmware_sd_stage(u->sd_storage,(uint8_t)u->owner,wire,sd_admit,sd_stream,&source,scratch,&r);
            }
        }
    }else e=eg_firmware_sd_verify(u->sd_storage,(uint8_t)u->owner,sd_admit,scratch,&r);
    free(scratch);
    printf("firmware SD bytes=%" PRIu32 " published=%u cleanup=%" PRId32 "\n",r.bytes,r.published,(int32_t)r.cleanup_error);
    if(!e&&install)e=eg_firmware_activate(u->firmware,u->lifecycle,0,NULL,0);
    if(!e&&download)puts("SD release verified; use firmware install confirm to select recovery");
    return e;
}
#endif
#ifndef EG_BUILD_HAS_OTA_SINGLE
static esp_err_t stage(const eg_firmware_update_t *u)
{
    unsigned kind;esp_err_t e=route(u,&kind);if(e)return e;
    eg_firmware_status_t status;
    if(eg_firmware_status(u->firmware,&status)||status.phase!=EG_FW_READY)return ESP_ERR_INVALID_STATE;
    char manifest[RELEASE_URL_BYTES],image[RELEASE_URL_BYTES];
    if((e=endpoints(manifest,image)))return e;
    if(release_ca_size<=1)return ESP_ERR_NOT_SUPPORTED;
    eg_ota_https_config_t cfg={manifest,image,(const char *)release_ca,release_ca_size};
    uint8_t *scratch=malloc(EG_OTA_HTTPS_BUFFER_BYTES);eg_ota_https_result_t r;
    if(!scratch)return ESP_ERR_NO_MEM;
    e=eg_ota_https_download(u->firmware->context,u->network,kind,u->owner,&cfg,scratch,&r);
    free(scratch);
    printf("firmware stage token=%" PRIu32 " bytes=%" PRIu32 " cleanup=%" PRId32 "\n",r.token,r.written_bytes,(int32_t)r.cleanup_error);
    return e;
}
static bool token_parse(const char *s,uint32_t *v)
{
    *v=0;if(!*s)return false;
    do{unsigned d=(unsigned)(*s-'0');if(d>9||*v>(UINT32_MAX-d)/10)return false;*v=*v*10+d;}while(*++s);
    return *v!=0;
}
static esp_err_t activate_ab(const eg_firmware_update_t *u,uint32_t token)
{
    uint8_t scratch[1024];
    return eg_firmware_activate(u->firmware,u->lifecycle,token,scratch,sizeof(scratch));
}
#endif
bool eg_firmware_update_line(char *line,const eg_firmware_update_t *u,bool *restart)
{
    if(!line||strncmp(line,"firmware",8)||(line[8]&&line[8]!=' '))return false;
    const char *cmd=line[8]?line+9:"help";
    esp_err_t e=ESP_ERR_INVALID_ARG;
    if(!strcmp(cmd,"help")){
        puts("firmware status | source | source set HTTPS_BASE | source clear | check");
#ifdef EG_BUILD_HAS_OTA_SINGLE
        puts("firmware recovery confirm (verified SD/UART recovery; no live app write)");
#ifdef EG_BUILD_HAS_FIRMWARE_SD
        puts("firmware stage confirm | sd verify | install confirm (verified SD pair, then restart confirm)");
#endif
#else
        puts("firmware stage confirm | cancel TOKEN | activate TOKEN");
#endif
        puts("firmware accept healthy | reject confirm | restart confirm (then exit)");
        goto done;
    }
    if(!u||!u->firmware){e=ESP_ERR_INVALID_STATE;goto report;}
    if(!strcmp(cmd,"status")){
        eg_firmware_status_t s;e=eg_firmware_status(u->firmware,&s);
        if(!e)printf("firmware strategy=%u phase=%u running=%u boot=%u restart=%u\n",s.strategy,s.phase,s.running,s.boot,s.restart_ready);
    }else if(!strcmp(cmd,"source")){
        char url[EG_FIRMWARE_URL_MAX+1];e=eg_config_firmware_url_read(url);
        if(!e&&*url&&!eg_firmware_update_url_valid(url))e=ESP_ERR_INVALID_STATE;
        if(!e)printf("firmware source=%s\n",*url?url:"(unset)");
    }else if(!strncmp(cmd,"source set ",11)&&cmd[11])e=eg_firmware_update_source(u,cmd+11);
    else if(!strcmp(cmd,"source clear"))e=eg_firmware_update_source(u,"");
    else if(!strcmp(cmd,"check")){
        eg_firmware_release_t r;
        e=release_ca_size<=1?ESP_ERR_NOT_SUPPORTED:
          eg_firmware_update_discover(u,(const char *)release_ca,release_ca_size,&r);
        if(!e)printf("Authenticated release %u.%u.%u (%" PRIu32 " bytes); image not downloaded\n",r.version[0],r.version[1],r.version[2],r.image_bytes);
    }
#ifdef EG_BUILD_HAS_OTA_SINGLE
    else if(!strcmp(cmd,"recovery confirm"))e=eg_firmware_activate(u->firmware,u->lifecycle,0,NULL,0);
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    else if(!strcmp(cmd,"stage confirm"))e=sd_action(u,false,true);
    else if(!strcmp(cmd,"sd verify"))e=sd_action(u,false,false);
    else if(!strcmp(cmd,"install confirm"))e=sd_action(u,true,false);
#endif
#else
    else if(!strcmp(cmd,"stage confirm"))e=stage(u);
    else if(!strncmp(cmd,"cancel ",7)){
        uint32_t token;if(ready(u)&&token_parse(cmd+7,&token))e=eg_ota_cancel(u->firmware->context,token);
    }else if(!strncmp(cmd,"activate ",9)){
        uint32_t token;if(token_parse(cmd+9,&token))e=activate_ab(u,token);
    }
#endif
    else if(!strcmp(cmd,"accept healthy")){
        const eg_firmware_health_t health={EG_FW_CHECK_SELF_TEST,EG_FW_CHECK_SELF_TEST,0};
        e=eg_firmware_accept(u->firmware,u->lifecycle,&health);
    }else if(!strcmp(cmd,"reject confirm"))e=eg_firmware_reject(u->firmware,u->lifecycle);
    else if(!strcmp(cmd,"restart confirm")&&restart&&eg_firmware_restart_ready(u->firmware)){
        *restart=true;e=ESP_OK;puts("Restart armed; type exit to shut down and restart");
    }
report:
    printf("firmware error=%" PRId32 "\n",(int32_t)e);
done:
    fputs("> ",stdout);fflush(stdout);return true;
}
