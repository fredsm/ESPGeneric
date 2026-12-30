#include "eg_firmware_update.h"
#include "eg_ota_https_transport.h"
#include "eg_features_generated.h"
#include "firmware_ca.h"
#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
#include "recovery_request.h"
_Static_assert(EG_FIRMWARE_URL_MAX==EG_REC_URL_MAX,"URL capacity mismatch");
#endif
#ifdef EG_BUILD_HAS_FIRMWARE_SD
#include "eg_firmware_sd.h"
#include "eg_ota_single.h"
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include "esp_timer.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#ifdef EG_BUILD_HAS_OTA_SINGLE
#include "recovery_policy.h"
#include "eg_ota_crypto.h"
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
static esp_err_t discover(const eg_firmware_update_t *u,const char *ca,size_t ca_bytes,
                          eg_firmware_release_t *out,bool borrow,unsigned kind)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_firmware_release_t){0};
    if(!ca||!ca_bytes||ca_bytes>EG_OTA_HTTPS_CA_MAX)return ESP_ERR_INVALID_ARG;
    esp_err_t e=borrow?ESP_OK:route(u,&kind);if(e)return e;
    eg_firmware_status_t status;
    if(eg_firmware_status(u->firmware,&status)||status.phase!=EG_FW_READY)return ESP_ERR_INVALID_STATE;
    char manifest[RELEASE_URL_BYTES],image[RELEASE_URL_BYTES];
    if((e=endpoints(manifest,image)))return e;
    eg_ota_https_config_t cfg={manifest,image,ca,ca_bytes,borrow};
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
esp_err_t eg_firmware_update_discover(const eg_firmware_update_t *u,const char *ca,size_t ca_bytes,eg_firmware_release_t *out)
{return discover(u,ca,ca_bytes,out,false,0);}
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
static esp_err_t sd_action(const eg_firmware_update_t *u,bool install,bool download,bool borrow,unsigned leased_kind)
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
        if(!e){if(borrow)kind=leased_kind;else e=route(u,&kind);}
        if(!e)e=endpoints(manifest,image);
        if(!e){
            eg_ota_https_config_t cfg={manifest,image,(const char *)release_ca,release_ca_size,borrow};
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
static esp_err_t stage(const eg_firmware_update_t *u,bool borrow,unsigned kind,uint32_t *token)
{
    esp_err_t e=borrow?ESP_OK:route(u,&kind);if(e)return e;
    eg_firmware_status_t status;
    if(eg_firmware_status(u->firmware,&status)||status.phase!=EG_FW_READY)return ESP_ERR_INVALID_STATE;
    char manifest[RELEASE_URL_BYTES],image[RELEASE_URL_BYTES];
    if((e=endpoints(manifest,image)))return e;
    if(release_ca_size<=1)return ESP_ERR_NOT_SUPPORTED;
    eg_ota_https_config_t cfg={manifest,image,(const char *)release_ca,release_ca_size,borrow};
    uint8_t *scratch=malloc(EG_OTA_HTTPS_BUFFER_BYTES);eg_ota_https_result_t r;
    if(!scratch)return ESP_ERR_NO_MEM;
    e=eg_ota_https_download(u->firmware->context,u->network,kind,u->owner,&cfg,scratch,&r);
    free(scratch);
    if(token)*token=r.token;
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
/* Only borrow a connection under the configured manager policy. STA needs
 * an already connected explicit profile; Ethernet AUTO can establish DHCP.
 * Never change modes, force routes, or claim a pre-existing owner lease. */
static esp_err_t hold_route(const eg_firmware_update_t *u,unsigned *kind)
{
    if(!ready(u)||!u->network||!u->network->connections||u->owner>=EG_CONN_OWNER_LIMIT)return ESP_ERR_INVALID_STATE;
    eg_network_t *net=u->network;eg_connectivity_t *conn=net->connections;
    esp_err_t e=eg_net_pump(net,0);if(e)return e;
    unsigned k;if((e=route(u,&k)))return e;
    if(k!=EG_CONN_STA&&k!=EG_CONN_ETHERNET)k=EG_CONN_ETHERNET;
    eg_conn_diag_t d;
    if((e=eg_conn_diagnostic(conn,k,&d)))return e;
    if(!d.board||!d.compiled||!d.running||d.status.mode==EG_CONN_OFF||
       (d.status.owners&(UINT32_C(1)<<u->owner))||
       (k==EG_CONN_STA&&!d.ready))return ESP_ERR_INVALID_STATE;
    if((e=eg_conn_request(conn,k,u->owner)))return e;
    int64_t start=esp_timer_get_time();
    for(;;){
        if((e=eg_net_pump(net,0)))break;
        unsigned actual;eg_conn_status_t c;
        if((e=eg_conn_status(conn,k,&c)))break;
        if(!(c.owners&(UINT32_C(1)<<u->owner))||c.state==EG_CONN_FAILED||c.state==EG_CONN_QUARANTINED){e=ESP_ERR_INVALID_STATE;break;}
        if((e=route(u,&actual)))break;
        if(actual==k&&c.state==EG_CONN_READY){*kind=k;return ESP_OK;}
        if(actual!=EG_NET_NONE&&actual!=k){e=ESP_ERR_INVALID_STATE;break;}
        if(esp_timer_get_time()-start>=INT64_C(15000000)){e=ESP_ERR_TIMEOUT;break;}
        /* A bounded owner wait; no background task or busy loop. */
        vTaskDelay(pdMS_TO_TICKS(100)?pdMS_TO_TICKS(100):1);
    }
    esp_err_t release=eg_conn_release(conn,k,u->owner);return release?release:e;
}
static esp_err_t source_ready(const eg_firmware_update_t *u)
{
    if(!ready(u))return ESP_ERR_INVALID_STATE;
    if(release_ca_size<=1)return ESP_ERR_NOT_SUPPORTED;
    eg_firmware_status_t status;
    if(eg_firmware_status(u->firmware,&status)||status.phase!=EG_FW_READY)return ESP_ERR_INVALID_STATE;
    char source[EG_FIRMWARE_URL_MAX+1];esp_err_t e=eg_config_firmware_url_read(source);
    return e?e:eg_firmware_update_url_valid(source)?ESP_OK:ESP_ERR_INVALID_STATE;
}
static esp_err_t check_release(const eg_firmware_update_t *u,eg_firmware_release_t *out)
{
    esp_err_t e=source_ready(u);if(e)return e;
    unsigned kind;e=hold_route(u,&kind);if(e)return e;
    e=discover(u,(const char *)release_ca,release_ca_size,out,true,kind);
    esp_err_t cleanup=eg_conn_release(u->network->connections,kind,u->owner);
    return e?e:cleanup;
}

#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
static esp_err_t network_apply(const eg_firmware_update_t *u)
{
    esp_err_t e=source_ready(u);if(e)return e;
#if CONFIG_IDF_TARGET_ESP32S3
    eg_rec_wifi_t wifi={0};e=eg_config_recovery_net_read(true,&wifi,sizeof(wifi));
    bool configured=!e&&eg_rec_wifi_valid(&wifi);eg_rec_wipe(&wifi,sizeof(wifi));
    if(!configured)return e?e:ESP_ERR_INVALID_STATE;
#endif
    eg_rec_request_t req={0};
    e=eg_config_recovery_net_read(false,&req,sizeof(req));
    if(e!=ESP_ERR_NOT_FOUND)return e?e:ESP_ERR_INVALID_STATE; /* explicit clearance only */
    memset(&req,0,sizeof(req));memcpy(req.magic,"EGN1",4);
    e=eg_config_firmware_url_read(req.base);if(e||!eg_firmware_update_url_valid(req.base))return e?e:ESP_ERR_INVALID_STATE;
    char m[RELEASE_URL_BYTES],image[RELEASE_URL_BYTES];
    size_t n=strlen(req.base);const char *slash=req.base[n-1]=='/'?"":"/";
    int a=snprintf(m,sizeof(m),"%s%sfirmware.manifest",req.base,slash);
    int b=snprintf(image,sizeof(image),"%s%sfirmware.bin",req.base,slash);
    if(a<0||b<0||(size_t)a>=sizeof(m)||(size_t)b>=sizeof(image))return ESP_ERR_INVALID_SIZE;
    unsigned kind;e=hold_route(u,&kind);if(e)return e;
    eg_ota_https_config_t cfg={m,image,(const char *)release_ca,release_ca_size,true};
    e=eg_ota_https_fetch_manifest(u->network,kind,u->owner,&cfg,req.manifest);
    if(!e){eg_firmware_release_t release;e=single_manifest(req.manifest,&release);}
    esp_err_t cleanup=eg_conn_release(u->network->connections,kind,u->owner);if(!e)e=cleanup;
    if(e)return e;
    if(!eg_rec_request_valid(&req))return ESP_ERR_INVALID_STATE;
    e=eg_config_recovery_net_write(u->config,false,&req,sizeof(req));if(e)return e;
    e=eg_firmware_activate(u->firmware,u->lifecycle,0,NULL,0);
    if(!e&&!eg_firmware_restart_ready(u->firmware))e=ESP_ERR_INVALID_STATE;
    if(e){cleanup=eg_config_recovery_net_clear(u->config,false);if(cleanup)e=cleanup;}
    return e;
}
#endif

eg_fw_update_method_t eg_firmware_update_method(void)
{
#if defined(EG_BUILD_HAS_FIRMWARE_SD)
    return EG_FW_UPDATE_SD;
#elif defined(EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS)
    return EG_FW_UPDATE_SINGLE;
#elif defined(EG_BUILD_HAS_OTA_SINGLE)
    return EG_FW_UPDATE_NONE;
#else
    return EG_FW_UPDATE_AB;
#endif
}

static const char *method_name(eg_fw_update_method_t method)
{
    switch(method){
    case EG_FW_UPDATE_AB:return "ab";
    case EG_FW_UPDATE_SD:return "sd";
    case EG_FW_UPDATE_SINGLE:return "single";
    default:return "manual recovery";
    }
}
esp_err_t eg_firmware_update_apply(const eg_firmware_update_t *u,eg_fw_update_method_t method)
{
#if defined(EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS)
    return method==EG_FW_UPDATE_SINGLE?network_apply(u):ESP_ERR_NOT_SUPPORTED;
#elif defined(EG_BUILD_HAS_FIRMWARE_SD)
    if(method!=EG_FW_UPDATE_SD)return ESP_ERR_NOT_SUPPORTED;
#elif defined(EG_BUILD_HAS_OTA_SINGLE)
    (void)u;(void)method;return ESP_ERR_NOT_SUPPORTED;
#else
    if(method!=EG_FW_UPDATE_AB)return ESP_ERR_NOT_SUPPORTED;
#endif
#if !defined(EG_BUILD_HAS_OTA_SINGLE) || defined(EG_BUILD_HAS_FIRMWARE_SD)
    esp_err_t e=source_ready(u);if(e)return e;
    unsigned kind;e=hold_route(u,&kind);if(e)return e;
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    e=sd_action(u,false,true,true,kind);
#else
    uint32_t token=0;e=stage(u,true,kind,&token);
#endif
    esp_err_t cleanup=eg_conn_release(u->network->connections,kind,u->owner);
    if(!e)e=cleanup;
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    if(!e)e=sd_action(u,true,false,false,0);
#else
    if(!e)e=activate_ab(u,token);
    /* A cleanup/activation failure must never grant a restart. Cancel only a
     * still-staged token from this call; never touch an activated partition. */
    if(e&&token){eg_ota_progress_t p;if(eg_ota_progress(u->firmware->context,&p)&&p.token==token&&p.state==EG_OTA_STAGED){
        esp_err_t cancel=eg_ota_cancel(u->firmware->context,token);if(cancel)e=cancel;}}
#endif
    return !e&&!eg_firmware_restart_ready(u->firmware)?ESP_ERR_INVALID_STATE:e;
#endif
}

bool eg_firmware_update_health_sample(const eg_lifecycle_t *lc,const eg_config_state_t *cfg,size_t free_bytes,size_t largest_bytes)
{
    const eg_firmware_health_t evidence={EG_FW_CHECK_SELF_TEST,EG_FW_CHECK_SELF_TEST,0};
    return cfg&&eg_config_writable(cfg)&&!eg_config_safe_requested(cfg)&&
        free_bytes>=16384u&&largest_bytes>=4096u&&eg_firmware_health(lc,&evidence)==EG_FW_HEALTH_READY;
}

bool eg_firmware_update_line(char *line,const eg_firmware_update_t *u,bool *restart)
{
    if(!line||strncmp(line,"firmware",8)||(line[8]&&line[8]!=' '))return false;
    const char *cmd=line[8]?line+9:"help";
    esp_err_t e=ESP_ERR_INVALID_ARG;
    if(!strcmp(cmd,"help")){
        puts("firmware status | method | source | source set HTTPS_BASE | source clear | check");
        if(eg_firmware_update_method()!=EG_FW_UPDATE_NONE)puts("firmware update confirm (provisioned method)");
#ifdef EG_BUILD_HAS_OTA_SINGLE
        puts("firmware recovery confirm (verified SD/UART recovery; no live app write)");
#ifdef EG_BUILD_HAS_FIRMWARE_SD
        puts("firmware stage confirm | sd verify | install confirm (verified SD pair, then restart confirm)");
#endif
#else
        puts("firmware stage confirm | cancel TOKEN | activate TOKEN");
#endif
#ifdef EG_BUILD_HAS_FIRMWARE_SD
        puts("firmware update sd confirm (verified SD staging and orderly restart)");
#elif defined(EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS)
        puts("firmware update single confirm (verified recovery request and orderly restart)");
        puts("firmware recovery request clear");
#if CONFIG_IDF_TARGET_ESP32S3
        puts("firmware recovery wifi HEX_SSID HEX_PASSWORD | recovery wifi clear");
#endif
#elif !defined(EG_BUILD_HAS_OTA_SINGLE)
        puts("firmware update ab confirm (verified inactive-slot staging and orderly restart)");
#endif
        puts("firmware health auto on | health auto off | health auto");
        puts("firmware accept healthy | reject confirm | restart confirm (then exit)");
        goto done;
    }
    if(!u||!u->firmware){e=ESP_ERR_INVALID_STATE;goto report;}
    if(!strcmp(cmd,"status")){
        eg_firmware_status_t s;e=eg_firmware_status(u->firmware,&s);
        if(!e)printf("firmware strategy=%u phase=%u running=%u boot=%u restart=%u\n",s.strategy,s.phase,s.running,s.boot,s.restart_ready);
        if(!e){
            bool automatic=false;esp_err_t policy=eg_config_firmware_auto_read(&automatic);
            printf("firmware version=%.32s method=%s https=%s health=%s\n",esp_app_get_description()->version,
                method_name(eg_firmware_update_method()),release_ca_size>1?"provisioned":"unprovisioned",
                policy?"unavailable":automatic?"automatic":"manual");
#ifdef EG_BUILD_HAS_FIRMWARE_SD
            printf("firmware sd automatic restoration=%s\n",eg_ota_single_sd_auto_available()?"available":"legacy recovery (manual restoration)");
#endif
        }
    }else if(!strcmp(cmd,"method")){
        printf("firmware update method=%s\n",method_name(eg_firmware_update_method()));e=ESP_OK;
    }else if(!strcmp(cmd,"source")){
        char url[EG_FIRMWARE_URL_MAX+1];e=eg_config_firmware_url_read(url);
        if(!e&&*url&&!eg_firmware_update_url_valid(url))e=ESP_ERR_INVALID_STATE;
        if(!e)printf("firmware source=%s\n",*url?url:"(unset)");
    }else if(!strncmp(cmd,"source set ",11)&&cmd[11])e=eg_firmware_update_source(u,cmd+11);
    else if(!strcmp(cmd,"source clear"))e=eg_firmware_update_source(u,"");
#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
    else if(!strcmp(cmd,"recovery request clear")){
        eg_firmware_status_t status;
        if(ready(u)&&!eg_firmware_status(u->firmware,&status)&&status.phase==EG_FW_READY)e=eg_config_recovery_net_clear(u->config,false);
    }
#if CONFIG_IDF_TARGET_ESP32S3
    else if(!strncmp(cmd,"recovery wifi ",14)){
        eg_firmware_status_t status;
        if(ready(u)&&!eg_firmware_status(u->firmware,&status)&&status.phase==EG_FW_READY){
            if(!strcmp(cmd+14,"clear"))e=eg_config_recovery_net_clear(u->config,true);
            else {eg_rec_wifi_t wifi;if(eg_rec_wifi_parse(cmd+14,&wifi))e=eg_config_recovery_net_write(u->config,true,&wifi,sizeof(wifi));eg_rec_wipe(&wifi,sizeof(wifi));}
        }
        /* Do not leave credentials in the command buffer or print them. */
        eg_rec_wipe(line,strlen(line));
    }
#endif
#endif
    else if(!strcmp(cmd,"health auto")){
        bool enabled;e=eg_config_firmware_auto_read(&enabled);if(!e)printf("firmware automatic trial health=%s\n",enabled?"on":"off");
    }else if(!strcmp(cmd,"health auto on")||!strcmp(cmd,"health auto off")){
        if(ready(u))e=eg_config_firmware_auto_write(u->config,!strcmp(cmd,"health auto on"));
    }else if(!strcmp(cmd,"update ab confirm")||!strcmp(cmd,"update sd confirm")||!strcmp(cmd,"update single confirm")||!strcmp(cmd,"update confirm")){
        if(restart&&u->exit_requested){
            eg_fw_update_method_t method=!strcmp(cmd,"update ab confirm")?EG_FW_UPDATE_AB:!strcmp(cmd,"update sd confirm")?EG_FW_UPDATE_SD:!strcmp(cmd,"update single confirm")?EG_FW_UPDATE_SINGLE:eg_firmware_update_method();
            e=eg_firmware_update_apply(u,method);
            if(!e){*restart=true;*u->exit_requested=true;puts("Verified update selected; orderly restart requested");}
        }
    }else if(!strcmp(cmd,"check")){
        eg_firmware_release_t r;
        e=check_release(u,&r);
        if(!e)printf("Authenticated release %u.%u.%u (%" PRIu32 " bytes); image not downloaded\n",r.version[0],r.version[1],r.version[2],r.image_bytes);
    }
#ifdef EG_BUILD_HAS_OTA_SINGLE
    else if(!strcmp(cmd,"recovery confirm"))e=eg_firmware_activate(u->firmware,u->lifecycle,0,NULL,0);
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    else if(!strcmp(cmd,"stage confirm"))e=sd_action(u,false,true,false,0);
    else if(!strcmp(cmd,"sd verify"))e=sd_action(u,false,false,false,0);
    else if(!strcmp(cmd,"install confirm"))e=sd_action(u,true,false,false,0);
#endif
#else
    else if(!strcmp(cmd,"stage confirm"))e=stage(u,false,0,NULL);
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
