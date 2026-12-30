#include "eg_firmware_update.h"
#include "eg_ota_https_transport.h"
#include "nvs.h"
#include "eg_console.h"
#include "esp_app_desc.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "eg_features_generated.h"
#ifndef EG_BUILD_HAS_OTA_SINGLE
#include "eg_ota_https.h"
#endif
static char saved[EG_FIRMWARE_URL_MAX+1];
static unsigned opens,commits,fetches;
static bool fail_commit,bad_sig,malformed;
static uint8_t phase=EG_FW_READY,version=3,high=2;
static eg_network_t net;
static eg_firmware_t fw;
static eg_lifecycle_t lifecycle={.valid=true,.attempted=true,.mode=EG_BOOT_NORMAL};
static eg_config_state_t config={.status=EG_CONFIG_DEFAULTS};
static eg_firmware_update_t u={&fw,&net,&lifecycle,&config,23};
esp_err_t nvs_flash_init_partition(const char *p){assert(!strcmp(p,"eg_config"));++opens;return ESP_OK;}
esp_err_t nvs_flash_deinit_partition(const char *p){assert(!strcmp(p,"eg_config")&&opens);--opens;return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,nvs_open_mode_t m,nvs_handle_t *h)
{(void)m;assert(!strcmp(p,"eg_config"));*h=!strcmp(ns,"firmware")?1:2;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1||h==2);}
esp_err_t nvs_get_str(nvs_handle_t h,const char *k,char *s,size_t *n)
{assert(h==1&&!strcmp(k,"url_v1"));size_t len=strlen(saved)+1;if(*n<len)return ESP_ERR_NVS_INVALID_LENGTH;memcpy(s,saved,len);*n=len;return ESP_OK;}
esp_err_t nvs_set_str(nvs_handle_t h,const char *k,const char *s)
{assert(h==1&&!strcmp(k,"url_v1"));if(!fail_commit)strcpy(saved,s);return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1);++commits;return fail_commit?ESP_FAIL:ESP_OK;}
static void wire(uint8_t *m,uint8_t v)
{memset(m,0,148);memcpy(m,"EGU1",4);m[4]=1;m[5]=2;m[6]=1;m[8]=96;m[12]=v;memset(m+20,0xab,32);m[84]=1;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *k,void *p,size_t *len)
{assert(h==2&&!strcmp(k,"checkpoint")&&*len>=148);wire(p,high);*len=148;return ESP_OK;}
esp_err_t eg_net_route(const eg_network_t *n,uint8_t *p,uint8_t *a)
{assert(n==&net);*p=*a=EG_CONN_STA;return ESP_OK;}
esp_err_t eg_firmware_status(const eg_firmware_t *f,eg_firmware_status_t *s)
{assert(f==&fw);*s=(eg_firmware_status_t){.phase=phase};return ESP_OK;}
esp_err_t eg_ota_https_fetch_manifest(eg_network_t *n,unsigned k,unsigned o,const eg_ota_https_config_t *c,uint8_t m[EG_FIRMWARE_MANIFEST_BYTES])
{assert(n==&net&&k==EG_CONN_STA&&o==23&&c->ca_bytes==3);assert(!strcmp(c->manifest_url,"https://example.org/release/firmware.manifest"));assert(!strcmp(c->image_url,"https://example.org/release/firmware.bin"));++fetches;wire(m,version);if(malformed)m[0]=0;return ESP_OK;}
esp_err_t eg_firmware_activate(eg_firmware_t *f,const eg_lifecycle_t *l,uint32_t t,void *s,size_t n)
{(void)f;(void)l;(void)t;(void)s;(void)n;return ESP_ERR_INVALID_STATE;}
esp_err_t eg_firmware_accept(eg_firmware_t *f,const eg_lifecycle_t *l,const eg_firmware_health_t *h)
{(void)f;(void)l;(void)h;return ESP_ERR_INVALID_STATE;}
esp_err_t eg_firmware_reject(eg_firmware_t *f,const eg_lifecycle_t *l)
{(void)f;(void)l;return ESP_ERR_INVALID_STATE;}
bool eg_firmware_restart_ready(const eg_firmware_t *f){(void)f;return false;}
#ifdef EG_BUILD_HAS_OTA_SINGLE
static esp_app_desc_t desc={.version="1.0.0"};
const esp_app_desc_t *esp_app_get_description(void){return &desc;}
esp_err_t eg_ota_verify_signature(const uint8_t *m,size_t n,const uint8_t sig[64])
{assert(m&&n==84&&sig[0]==1);return bad_sig?ESP_ERR_INVALID_CRC:ESP_OK;}
#else
esp_err_t eg_ota_manifest_check(const eg_ota_t *o,const uint8_t *m,size_t n,eg_ota_manifest_info_t *i)
{(void)o;assert(n==148);if(bad_sig||m[0]!='E')return ESP_ERR_INVALID_CRC;*i=(eg_ota_manifest_info_t){.candidate={.image_bytes=96},.version={version}};return ESP_OK;}
esp_err_t eg_ota_https_download(eg_ota_t *o,eg_network_t *n,unsigned k,unsigned own,const eg_ota_https_config_t *c,uint8_t s[EG_OTA_HTTPS_BUFFER_BYTES],eg_ota_https_result_t *r)
{(void)o;(void)n;(void)k;(void)own;(void)c;(void)s;*r=(eg_ota_https_result_t){0};return ESP_ERR_INVALID_STATE;}
esp_err_t eg_ota_cancel(eg_ota_t *o,uint32_t t){(void)o;(void)t;return ESP_ERR_INVALID_STATE;}
#endif
int main(void)
{
    eg_console_parser_t parser={0};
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
    puts("firmware update URL/discovery passed");return 0;
}
