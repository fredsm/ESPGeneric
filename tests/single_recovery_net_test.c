#include <assert.h>
#include <stdio.h>
#include <string.h>
#define EG_REC_NET_LAYOUT 1
#define UART_NUM_0 0
#include "esp_err.h"
esp_err_t uart_flush_input(int port);
#include "recovery_main.c"

static const esp_partition_t factory={.type=ESP_PARTITION_TYPE_APP,.subtype=ESP_PARTITION_SUBTYPE_APP_FACTORY,.address=0x10000,.size=EG_SINGLE_RECOVERY_SIZE};
static const esp_partition_t app={.type=ESP_PARTITION_TYPE_APP,.subtype=ESP_PARTITION_SUBTYPE_APP_OTA_0,.address=EG_SINGLE_APP_OFFSET,.size=0x300000};
static uint8_t flash[2048],stored[sizeof(eg_rec_checkpoint_t)],pending[sizeof(eg_rec_checkpoint_t)];
static size_t stored_len,pending_len,offset,flash_len;
static unsigned begins,commits;
static bool fail_write,fail_commit;
static eg_rec_request_t request;
static eg_rec_wifi_t wifi;
static bool request_present,erase_pending,fail_link,fail_second_header;
static unsigned opens,reads,links;
static uint8_t image[2048];
static esp_netif_t iface;

const esp_partition_t *esp_partition_find_first(esp_partition_type_t t,esp_partition_subtype_t s,const char *l)
{(void)t;(void)s;(void)l;return NULL;}
const esp_partition_t *esp_ota_get_running_partition(void){return &factory;}
const esp_partition_t *esp_ota_get_boot_partition(void){return &factory;}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p){(void)p;assert(0);return ESP_FAIL;}
esp_err_t esp_partition_read(const esp_partition_t *p,size_t off,void *data,size_t n)
{assert(p==&app&&off+n<=sizeof(flash));memcpy(data,flash+off,n);return ESP_OK;}
esp_err_t esp_ota_begin(const esp_partition_t *p,size_t size,esp_ota_handle_t *handle)
{assert(p==&app&&size==OTA_WITH_SEQUENTIAL_WRITES);begins++;offset=0;memset(flash,0xff,sizeof(flash));*handle=1;return ESP_OK;}
esp_err_t esp_ota_write(esp_ota_handle_t h,const void *data,size_t n)
{assert(h==1&&offset+n<=sizeof(flash));if(fail_write)return ESP_FAIL;memcpy(flash+offset,data,n);offset+=n;return ESP_OK;}
esp_err_t esp_ota_end(esp_ota_handle_t h){assert(h==1);flash_len=offset;return ESP_OK;}
esp_err_t esp_ota_abort(esp_ota_handle_t h){assert(h==1);return ESP_OK;}
esp_err_t esp_image_get_metadata(const esp_partition_pos_t *pos,esp_image_metadata_t *metadata)
{assert(pos->offset==app.address);metadata->image_len=(uint32_t)flash_len;return ESP_OK;}
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p,esp_app_desc_t *d)
{assert(p==&app);memset(d,0,sizeof(*d));memcpy(d->version,flash+48,32);return ESP_OK;}
esp_err_t eg_ota_verify_signature(const uint8_t *m,size_t n,const uint8_t sig[64])
{(void)m;assert(n==84);return sig[0]==0x5a?ESP_OK:ESP_ERR_INVALID_CRC;}
esp_err_t nvs_get_blob(nvs_handle_t n,const char *k,void *out,size_t *len)
{(void)n;
 if(!strcmp(k,EG_REC_REQ_KEY)){if(!request_present)return ESP_ERR_NVS_NOT_FOUND;assert(*len>=sizeof(request));memcpy(out,&request,sizeof(request));*len=sizeof(request);return ESP_OK;}
 if(!strcmp(k,EG_REC_WIFI_KEY)){assert(*len>=sizeof(wifi));memcpy(out,&wifi,sizeof(wifi));*len=sizeof(wifi);return ESP_OK;}
 assert(!strcmp(k,"checkpoint"));if(!stored_len)return ESP_ERR_NVS_NOT_FOUND;assert(*len>=stored_len);memcpy(out,stored,stored_len);*len=stored_len;return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t n,const char *k,const void *data,size_t len)
{(void)n;assert(!strcmp(k,"checkpoint")&&len<=sizeof(pending));memcpy(pending,data,len);pending_len=len;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t n)
{(void)n;if(fail_commit)return ESP_FAIL;if(erase_pending){request_present=false;erase_pending=false;return ESP_OK;}memcpy(stored,pending,pending_len);stored_len=pending_len;commits++;return ESP_OK;}
esp_err_t nvs_flash_init_partition(const char *p){(void)p;return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *k,nvs_open_mode_t mode,nvs_handle_t *n)
{(void)p;(void)k;(void)mode;*n=1;return ESP_OK;}
void nvs_close(nvs_handle_t n){(void)n;}
void esp_restart(void){assert(0);}
esp_err_t nvs_erase_key(nvs_handle_t n,const char *k){(void)n;assert(!strcmp(k,EG_REC_REQ_KEY));erase_pending=true;return ESP_OK;}
esp_err_t eg_rec_link_start(const eg_rec_wifi_t *w,esp_netif_t **out){(void)w;links++;*out=&iface;return fail_link?ESP_ERR_TIMEOUT:ESP_OK;}
esp_err_t eg_rec_link_stop(void){return ESP_OK;}
esp_err_t eg_rec_http_open(eg_rec_http_t *h,esp_netif_t *i,const char *u,const char *ca,size_t z,uint32_t n){
 (void)h;assert(i==&iface&&!strcmp(u,"https://example.org/release/firmware.bin")&&ca&&z>1&&n==sizeof(image));opens++;reads=0;return ESP_OK;}
esp_err_t eg_rec_http_read(void *h,void *data,size_t n){(void)h;assert(reads+n<=sizeof(image));memcpy(data,image+reads,n);
 if(fail_second_header&&opens==2&&!reads){((uint8_t*)data)[48]='9';}reads+=(unsigned)n;return ESP_OK;}
esp_err_t eg_rec_http_complete(eg_rec_http_t *h){(void)h;return reads==sizeof(image)?ESP_OK:ESP_FAIL;}
esp_err_t eg_rec_http_close(eg_rec_http_t *h){(void)h;return ESP_OK;}
esp_err_t uart_driver_install(int p,int r,int t,int q,void *v,int f){(void)p;(void)r;(void)t;(void)q;(void)v;(void)f;return ESP_FAIL;}
int uart_read_bytes(int p,void *d,uint32_t n,TickType_t t){(void)p;(void)d;(void)n;(void)t;return -1;}
esp_err_t uart_driver_delete(int p){(void)p;return ESP_OK;}
esp_err_t uart_flush_input(int p){(void)p;return ESP_OK;}
esp_err_t uart_wait_tx_done(int p,TickType_t t){(void)p;(void)t;return ESP_OK;}


static void prepare(unsigned version)
{
    memset(&request,0,sizeof(request));memset(image,0,sizeof(image));
    memcpy(request.magic,"EGN1",4);strcpy(request.base,"https://example.org/release");
    uint8_t *m=request.manifest;memcpy(m,"EGU1",4);m[4]=1;m[5]=2;m[6]=1;m[9]=8;m[12]=(uint8_t)version;m[84]=0x5a;
    memcpy(m+20,eg_recovery_compatibility,32);
    image[0]=0xe9;image[1]=1;image[23]=1;
#if CONFIG_IDF_TARGET_ESP32S3
    image[12]=9;
#else
    image[12]=18;
#endif
    uint32_t magic=ESP_APP_DESC_MAGIC_WORD;memcpy(image+32,&magic,4);
    snprintf((char *)image+48,32,"%u.0.0",version);
    unsigned got=0;assert(EVP_Digest(image,sizeof(image),m+52,&got,EVP_sha256(),NULL)&&got==32);
    request_present=true;opens=0;
}
int main(void)
{
    assert(eg_rec_wifi_parse("74657374 70617373776f7264",&wifi));
    eg_rec_wifi_t invalid;assert(!eg_rec_wifi_parse("00 70617373776f7264",&invalid));
    assert(!eg_rec_wifi_valid(&invalid));
    assert(network_install(&factory,&app,1)==ESP_ERR_NOT_FOUND&&!links&&!begins);
    prepare(1);request.manifest[84]=0;
    assert(network_install(&factory,&app,1)!=ESP_OK&&!links&&!begins);
    prepare(1);fail_link=true;
    assert(network_install(&factory,&app,1)==ESP_ERR_TIMEOUT&&!begins&&request_present);fail_link=false;
    image[2000]^=1;
    assert(network_install(&factory,&app,1)==ESP_ERR_INVALID_CRC&&!begins&&request_present);
    prepare(1);fail_second_header=true;
    assert(network_install(&factory,&app,1)==ESP_ERR_OTA_VALIDATE_FAILED&&!begins&&request_present);fail_second_header=false;
    opens=0;fail_write=true;
    assert(network_install(&factory,&app,1)!=ESP_OK&&begins==1&&request_present);fail_write=false;
    opens=0;assert(network_install(&factory,&app,1)==ESP_OK&&begins==2&&!request_present);
    assert(!memcmp(flash,image,sizeof(image)));
    prepare(2);fail_commit=true;
    assert(network_install(&factory,&app,1)!=ESP_OK&&begins==2&&request_present);
    return 0;
}
