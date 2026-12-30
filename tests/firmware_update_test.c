#include "eg_firmware_update.h"
#include "eg_ota_https_transport.h"
#include "nvs.h"
#include "eg_console.h"
#include "esp_app_desc.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "eg_features_generated.h"
#ifdef EG_BUILD_HAS_FIRMWARE_SD
#include "eg_firmware_sd.h"
bool eg_ota_single_sd_auto_available(void){return true;}
static eg_storage_t sd_storage;
static unsigned sd_stage_count,sd_verify_count,activations;
static bool bad_sd;
#endif
#ifndef EG_BUILD_HAS_OTA_SINGLE
#include "eg_ota_https.h"
#endif
#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
#include "recovery_request.h"
static eg_rec_request_t request;
static eg_rec_wifi_t recovery_wifi;
static bool requested,configured;
#endif
static char saved[EG_FIRMWARE_URL_MAX+1],auto_saved[2];
static unsigned opens,commits,fetches;
static bool fail_commit,bad_sig,malformed;
static uint8_t phase=EG_FW_READY,version=3,high=2;
static eg_connectivity_t conn;
static eg_network_t net={.connections=&conn};
static unsigned lease_count,release_count,route_kind=EG_CONN_STA,ready_after,wait_calls;
static bool net_off,release_error,finish_error,fail_download;
static int64_t clock_us;
static uint32_t owners;
static bool selected;
static unsigned ab_activations,cancels;

static eg_firmware_t fw;
static eg_lifecycle_t lifecycle={.valid=true,.attempted=true,.mode=EG_BOOT_NORMAL};
static eg_config_state_t config={.status=EG_CONFIG_DEFAULTS};
static eg_firmware_update_t u={.firmware=&fw,.network=&net,.lifecycle=&lifecycle,.config=&config,.owner=23};
esp_err_t nvs_flash_init_partition(const char *p){assert(!strcmp(p,"eg_config"));++opens;return ESP_OK;}
esp_err_t nvs_flash_deinit_partition(const char *p){assert(!strcmp(p,"eg_config")&&opens);--opens;return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,nvs_open_mode_t m,nvs_handle_t *h)
{(void)m;assert(!strcmp(p,"eg_config"));*h=!strcmp(ns,"firmware")?1:2;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1||h==2);}
esp_err_t nvs_get_str(nvs_handle_t h,const char *k,char *s,size_t *n)
{assert(h==1);const char *src=!strcmp(k,"url_v1")?saved:auto_saved;
if(!strcmp(k,"auto_v1")&&!*src)return ESP_ERR_NVS_NOT_FOUND;
size_t len=strlen(src)+1;if(*n<len)return ESP_ERR_NVS_INVALID_LENGTH;memcpy(s,src,len);*n=len;return ESP_OK;}
esp_err_t nvs_set_str(nvs_handle_t h,const char *k,const char *s)
{assert(h==1);if(!fail_commit)strcpy(!strcmp(k,"url_v1")?saved:auto_saved,s);return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1||h==2);++commits;return fail_commit?ESP_FAIL:ESP_OK;}
static void wire(uint8_t *m,uint8_t v)
{memset(m,0,148);memcpy(m,"EGU1",4);m[4]=1;m[5]=2;m[6]=1;m[8]=96;m[12]=v;memset(m+20,0xab,32);m[84]=1;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *k,void *p,size_t *len)
{assert(h==2);
#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
 if(!strcmp(k,EG_REC_REQ_KEY)){if(!requested)return ESP_ERR_NVS_NOT_FOUND;assert(*len>=sizeof(request));memcpy(p,&request,sizeof(request));*len=sizeof(request);return ESP_OK;}
 if(!strcmp(k,EG_REC_WIFI_KEY)){if(!configured)return ESP_ERR_NVS_NOT_FOUND;assert(*len>=sizeof(recovery_wifi));memcpy(p,&recovery_wifi,sizeof(recovery_wifi));*len=sizeof(recovery_wifi);return ESP_OK;}
#endif
 assert(!strcmp(k,"checkpoint")&&*len>=148);wire(p,high);*len=148;return ESP_OK;}
#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
esp_err_t nvs_set_blob(nvs_handle_t h,const char *k,const void *data,size_t len)
{assert(h==2);if(!strcmp(k,EG_REC_REQ_KEY)){assert(len==sizeof(request));memcpy(&request,data,len);requested=true;}
else {assert(!strcmp(k,EG_REC_WIFI_KEY)&&len==sizeof(recovery_wifi));memcpy(&recovery_wifi,data,len);configured=true;}return ESP_OK;}
esp_err_t nvs_erase_key(nvs_handle_t h,const char *k)
{assert(h==2);if(!strcmp(k,EG_REC_REQ_KEY))requested=false;else {assert(!strcmp(k,EG_REC_WIFI_KEY));configured=false;}return ESP_OK;}
#endif
esp_err_t eg_net_route(const eg_network_t *n,uint8_t *p,uint8_t *a)
{assert(n==&net);*p=*a=(uint8_t)route_kind;return ESP_OK;}
int64_t esp_timer_get_time(void){return clock_us;}
void vTaskDelay(TickType_t ticks){assert(ticks);clock_us+=100000;++wait_calls;if(ready_after&&wait_calls==ready_after)route_kind=EG_CONN_ETHERNET;}
esp_err_t eg_net_pump(eg_network_t *n,TickType_t ticks){assert(n==&net&&!ticks);return ESP_OK;}
esp_err_t eg_conn_diagnostic(const eg_connectivity_t *c,unsigned k,eg_conn_diag_t *d)
{assert(c==&conn);*d=(eg_conn_diag_t){.board=true,.compiled=true,.running=true,.ready=route_kind==k,.status={.mode=net_off?EG_CONN_OFF:EG_CONN_AUTO,.owners=owners}};return ESP_OK;}
esp_err_t eg_conn_request(eg_connectivity_t *c,unsigned k,unsigned o)
{assert(c==&conn&&(k==EG_CONN_ETHERNET||k==EG_CONN_STA)&&o==23&&!owners);owners=UINT32_C(1)<<o;++lease_count;return ESP_OK;}
esp_err_t eg_conn_status(const eg_connectivity_t *c,unsigned k,eg_conn_status_t *out)
{assert(c==&conn);*out=(eg_conn_status_t){.owners=owners,.state=route_kind==k?EG_CONN_READY:EG_CONN_CONNECTING};return ESP_OK;}
esp_err_t eg_conn_release(eg_connectivity_t *c,unsigned k,unsigned o)
{assert(c==&conn&&(k==EG_CONN_ETHERNET||k==EG_CONN_STA)&&owners==(UINT32_C(1)<<o));owners=0;++release_count;return release_error?ESP_FAIL:ESP_OK;}
eg_firmware_health_state_t eg_firmware_health(const eg_lifecycle_t *l,const eg_firmware_health_t *h)
{assert(l==&lifecycle&&h->required==EG_FW_CHECK_SELF_TEST);return l->mode==EG_BOOT_NORMAL?EG_FW_HEALTH_READY:EG_FW_HEALTH_BLOCKED;}
esp_err_t eg_firmware_status(const eg_firmware_t *f,eg_firmware_status_t *s)
{assert(f==&fw);*s=(eg_firmware_status_t){.phase=phase};return ESP_OK;}
esp_err_t eg_ota_https_fetch_manifest(eg_network_t *n,unsigned k,unsigned o,const eg_ota_https_config_t *c,uint8_t m[EG_FIRMWARE_MANIFEST_BYTES])
{assert(n==&net&&k==route_kind&&o==23&&c->ca_bytes==3);assert(c->borrow_lease==!!owners);assert(!strcmp(c->manifest_url,"https://example.org/release/firmware.manifest"));assert(!strcmp(c->image_url,"https://example.org/release/firmware.bin"));++fetches;wire(m,version);if(malformed)m[0]=0;return ESP_OK;}
esp_err_t eg_firmware_activate(eg_firmware_t *f,const eg_lifecycle_t *l,uint32_t t,void *s,size_t n)
{(void)f;(void)l;(void)t;(void)s;(void)n;
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    ++activations;selected=!finish_error;return finish_error?ESP_FAIL:ESP_OK;
#elif defined(EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS)
    assert(requested&&!owners);selected=!finish_error;return finish_error?ESP_FAIL:ESP_OK;
#elif !defined(EG_BUILD_HAS_OTA_SINGLE)
    ++ab_activations;assert(t==9&&!owners);selected=!finish_error;return finish_error?ESP_FAIL:ESP_OK;
#else
    return ESP_ERR_INVALID_STATE;
#endif
}
esp_err_t eg_firmware_accept(eg_firmware_t *f,const eg_lifecycle_t *l,const eg_firmware_health_t *h)
{(void)f;(void)l;(void)h;return ESP_ERR_INVALID_STATE;}
esp_err_t eg_firmware_reject(eg_firmware_t *f,const eg_lifecycle_t *l)
{(void)f;(void)l;return ESP_ERR_INVALID_STATE;}
bool eg_firmware_restart_ready(const eg_firmware_t *f){(void)f;return selected;}
static esp_app_desc_t desc={.version="1.0.0"};
const esp_app_desc_t *esp_app_get_description(void){return &desc;}
#ifdef EG_BUILD_HAS_OTA_SINGLE
esp_err_t eg_ota_verify_signature(const uint8_t *m,size_t n,const uint8_t sig[64])
{assert(m&&n==84&&sig[0]==1);return bad_sig?ESP_ERR_INVALID_CRC:ESP_OK;}
#else
esp_err_t eg_ota_manifest_check(const eg_ota_t *o,const uint8_t *m,size_t n,eg_ota_manifest_info_t *i)
{(void)o;assert(n==148);if(bad_sig||m[0]!='E')return ESP_ERR_INVALID_CRC;*i=(eg_ota_manifest_info_t){.candidate={.image_bytes=96},.version={version}};return ESP_OK;}
esp_err_t eg_ota_https_download(eg_ota_t *o,eg_network_t *n,unsigned k,unsigned own,const eg_ota_https_config_t *c,uint8_t s[EG_OTA_HTTPS_BUFFER_BYTES],eg_ota_https_result_t *r)
{(void)o;(void)s;assert(n==&net&&k==route_kind&&own==23&&c->borrow_lease);*r=(eg_ota_https_result_t){.token=9};return fail_download?ESP_FAIL:ESP_OK;}
esp_err_t eg_ota_cancel(eg_ota_t *o,uint32_t t){(void)o;assert(t==9);++cancels;return ESP_OK;}
bool eg_ota_progress(const eg_ota_t *o,eg_ota_progress_t *p){(void)o;*p=(eg_ota_progress_t){.token=9,.state=EG_OTA_STAGED};return true;}
#endif
#ifdef EG_BUILD_HAS_FIRMWARE_SD
esp_err_t eg_ota_https_stream_image(eg_network_t *n,unsigned kind,unsigned owner,
    const eg_ota_https_config_t *c,uint32_t bytes,uint8_t scratch[EG_OTA_HTTPS_BUFFER_BYTES],
    eg_ota_https_sink_t sink,void *ctx)
{
    assert(n==&net&&kind==route_kind&&owner==23&&bytes==96&&c->ca_bytes==3&&scratch&&sink);
    return sink(ctx,scratch,bytes);
}
static esp_err_t sd_sink(void *ctx,const uint8_t *p,size_t n)
{assert(!ctx&&p&&n==96);return ESP_OK;}
esp_err_t eg_firmware_sd_stage(eg_storage_t *s,uint8_t owner,const uint8_t m[EG_FW_SD_MANIFEST],
    eg_fw_sd_admit_t admit,eg_fw_sd_stream_t stream,void *ctx,uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_result_t *r)
{
    assert(s==&sd_storage&&owner==23&&scratch);
    esp_err_t e=admit(m);if(e)return e;
    ++sd_stage_count;e=stream(ctx,96,scratch,sd_sink,NULL);
    *r=(eg_fw_sd_result_t){.published=!e,.bytes=96};return e;
}
esp_err_t eg_firmware_sd_verify(eg_storage_t *s,uint8_t owner,eg_fw_sd_admit_t admit,
    uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_result_t *r)
{
    assert(s==&sd_storage&&owner==23&&scratch);
    ++sd_verify_count;
    if(bad_sd)return ESP_ERR_INVALID_CRC;
    uint8_t m[148];wire(m,version);esp_err_t e=admit(m);
    *r=(eg_fw_sd_result_t){.published=!e,.bytes=96};return e;
}
#endif
int main(void)
{
    eg_console_parser_t parser={0};
#if defined(EG_BUILD_HAS_FIRMWARE_SD)
    assert(eg_firmware_update_method()==EG_FW_UPDATE_SD);
#elif defined(EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS)
    assert(eg_firmware_update_method()==EG_FW_UPDATE_SINGLE);
#elif defined(EG_BUILD_HAS_OTA_SINGLE)
    assert(eg_firmware_update_method()==EG_FW_UPDATE_NONE);
#else
    assert(eg_firmware_update_method()==EG_FW_UPDATE_AB);
#endif
    char method_line[]="firmware method",status_line[]="firmware status";bool status_restart=false;
    assert(eg_firmware_update_line(method_line,&u,&status_restart)&&!status_restart);
    assert(eg_firmware_update_line(status_line,&u,&status_restart)&&!status_restart);
    const char *prefix="firmware source set https://";
    for(const char *c=prefix;*c;++c)assert(eg_console_feed(&parser,(uint8_t)*c)==EG_CONSOLE_NONE);
    for(unsigned i=0;i<EG_FIRMWARE_URL_MAX-8;i++)assert(eg_console_feed(&parser,'a')==EG_CONSOLE_NONE);
    assert(eg_console_feed(&parser,10)==EG_CONSOLE_INVALID&&strlen(parser.line)==strlen(prefix)+EG_FIRMWARE_URL_MAX-8);
    for(unsigned i=0;i<EG_CONSOLE_LINE_SIZE;i++)assert(eg_console_feed(&parser,'a')==EG_CONSOLE_NONE);
    assert(eg_console_feed(&parser,10)==EG_CONSOLE_INVALID&&!parser.line[0]);
    const char *invalid[]={"","http://host","https://","https://user@site","https://example.org/#x","https://example.org?a=b","https://example.org/../a","https://example.org/%2e","https://example.org:65536","https://example.org//bad","https://example.org/white space","https://example.org:0"};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++)assert(!eg_firmware_update_url_valid(invalid[i]));
    assert(eg_firmware_update_url_valid("https://example.org:443/release/"));
    char long_url[EG_FIRMWARE_URL_MAX+2];memset(long_url,'a',sizeof(long_url));memcpy(long_url,"https://",8);long_url[sizeof(long_url)-1]=0;assert(!eg_firmware_update_url_valid(long_url));
    assert(!eg_firmware_update_source(&u,"https://example.org/release")&&commits==1&&!opens);
    assert(!eg_firmware_update_source(&u,"https://example.org/release")&&commits==1);
    assert(eg_firmware_update_source(&u,"http://bad")&&commits==1);
    fail_commit=true;assert(eg_firmware_update_source(&u,"https://bad.example")&&!opens);fail_commit=false;
    eg_firmware_release_t result;
    assert(!eg_firmware_update_discover(&u,"CA",3,&result)&&result.image_bytes==96&&result.version[0]==3&&fetches==1&&!opens);
    bad_sig=true;assert(eg_firmware_update_discover(&u,"CA",3,&result)&&!result.image_bytes);bad_sig=false;
    malformed=true;assert(eg_firmware_update_discover(&u,"CA",3,&result)&&!result.image_bytes);malformed=false;
#ifdef EG_BUILD_HAS_OTA_SINGLE
    version=2;assert(eg_firmware_update_discover(&u,"CA",3,&result)&&!result.image_bytes);
#endif
    unsigned before=fetches;
    phase=EG_FW_TRIAL;assert(eg_firmware_update_discover(&u,"CA",3,&result)&&fetches==before);phase=EG_FW_READY;
    lifecycle.mode=EG_BOOT_SAFE;assert(eg_firmware_update_source(&u,"")&&eg_firmware_update_discover(&u,"CA",3,&result)&&fetches==before);
    lifecycle.mode=EG_BOOT_NORMAL;assert(!eg_firmware_update_source(&u,"")&&!opens);
    assert(eg_firmware_update_discover(&u,"CA",3,&result)&&fetches==before);
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    u.sd_storage=&sd_storage;version=3;
    assert(!eg_firmware_update_source(&u,"https://example.org/release"));
    char stage_line[]="firmware stage confirm",verify_line[]="firmware sd verify",install_line[]="firmware install confirm";
    bool restart=false;
    assert(eg_firmware_update_line(stage_line,&u,&restart)&&sd_stage_count==1&&!activations&&!restart);
    assert(eg_firmware_update_line(verify_line,&u,&restart)&&sd_verify_count==1&&!activations);
    bad_sd=true;assert(eg_firmware_update_line(install_line,&u,&restart)&&sd_verify_count==2&&!activations);
    bad_sd=false;assert(eg_firmware_update_line(install_line,&u,&restart)&&sd_verify_count==3&&activations==1&&!restart);
#endif
    bool enabled=true;
    assert(!eg_config_firmware_auto_read(&enabled)&&!enabled);
    assert(!eg_config_firmware_auto_write(&config,true)&&!eg_config_firmware_auto_read(&enabled)&&enabled);
    unsigned old_commits=commits;
    assert(!eg_config_firmware_auto_write(&config,true)&&commits==old_commits);
    assert(!eg_config_firmware_auto_write(&config,false)&&!eg_config_firmware_auto_read(&enabled)&&!enabled);
    strcpy(auto_saved,"x");assert(eg_config_firmware_auto_read(&enabled)&&!enabled);auto_saved[0]=0;
    assert(eg_firmware_update_health_sample(&lifecycle,&config,16384,4096));
    assert(!eg_firmware_update_health_sample(&lifecycle,&config,16383,4096));
    assert(!eg_firmware_update_health_sample(&lifecycle,&config,16384,4095));
    lifecycle.mode=EG_BOOT_DEGRADED;assert(!eg_firmware_update_health_sample(&lifecycle,&config,32768,8192));lifecycle.mode=EG_BOOT_NORMAL;
    assert(!eg_firmware_update_source(&u,"https://example.org/release"));
    selected=false;
#ifdef EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS
    version=3;
#if CONFIG_IDF_TARGET_ESP32S3
    assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SINGLE)!=ESP_OK&&!requested);
    char wifi_line[]="firmware recovery wifi 74657374 70617373776f7264";bool wifi_restart=false;
    assert(eg_firmware_update_line(wifi_line,&u,&wifi_restart)&&configured&&!wifi_restart&&!wifi_line[0]);
#endif
    assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SD)==ESP_ERR_NOT_SUPPORTED);
    release_error=true;assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SINGLE)!=ESP_OK&&!requested&&!selected);release_error=false;
    finish_error=true;assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SINGLE)!=ESP_OK&&!requested&&!selected);finish_error=false;
    char net_line[]="firmware update confirm";bool reboot=false,leave=false;u.exit_requested=&leave;
    assert(eg_firmware_update_line(net_line,&u,&reboot)&&requested&&selected&&reboot&&leave&&!owners);
    assert(eg_rec_request_valid(&request));
    selected=false;
    assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SINGLE)!=ESP_OK);
    char clear_line[]="firmware recovery request clear";reboot=false;
    assert(eg_firmware_update_line(clear_line,&u,&reboot)&&!requested&&!reboot);
#elif !defined(EG_BUILD_HAS_OTA_SINGLE) || defined(EG_BUILD_HAS_FIRMWARE_SD)
#ifdef EG_BUILD_HAS_FIRMWARE_SD
    const eg_fw_update_method_t method=EG_FW_UPDATE_SD;
    char update_line[]="firmware update confirm";
#else
    const eg_fw_update_method_t method=EG_FW_UPDATE_AB;
    char update_line[]="firmware update confirm";
#endif
    bool reboot=false,leave=false;u.exit_requested=&leave;
    assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SINGLE)==ESP_ERR_NOT_SUPPORTED&&!lease_count);
    net_off=true;assert(eg_firmware_update_apply(&u,method)&&!lease_count);net_off=false;
    release_error=true;assert(eg_firmware_update_apply(&u,method)&&!selected&&!owners&&lease_count==release_count);release_error=false;
    finish_error=true;assert(eg_firmware_update_apply(&u,method)&&!selected&&!owners&&lease_count==release_count);finish_error=false;
    route_kind=EG_NET_NONE;ready_after=2;wait_calls=0;
    assert(eg_firmware_update_line(update_line,&u,&reboot)&&reboot&&leave&&selected&&!owners&&lease_count==release_count&&wait_calls==2);
    selected=false;reboot=leave=false;route_kind=EG_NET_NONE;ready_after=0;wait_calls=0;
    assert(eg_firmware_update_apply(&u,method)==ESP_ERR_TIMEOUT&&!owners&&lease_count==release_count&&!selected);
#else
    assert(eg_firmware_update_apply(&u,EG_FW_UPDATE_SINGLE)==ESP_ERR_NOT_SUPPORTED&&!lease_count);
#endif
    /* Discovery now uses the same bounded lease path; no flash or activation. */
    route_kind=EG_CONN_STA;version=3;selected=false;
    char check_line[]="firmware check";bool check_restart=false;
    unsigned old_fetch=fetches,old_leases=lease_count;
    assert(eg_firmware_update_line(check_line,&u,&check_restart)&&fetches==old_fetch+1&&lease_count==old_leases+1&&release_count==lease_count&&!check_restart&&!selected&&!owners);
    assert(!eg_firmware_update_source(&u,""));old_leases=lease_count;
    assert(eg_firmware_update_line(check_line,&u,&check_restart)&&lease_count==old_leases);
    (void)ab_activations;(void)cancels;(void)fail_download;(void)finish_error;
    puts("firmware update URL/discovery, coordinator and health policy passed");return 0;
}
