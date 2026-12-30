#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(path,mode) _mkdir(path)
#define fsync _commit
#endif
#define EG_REC_SD 1
#define EG_REC_SD_ROOT "card"
#define UART_NUM_0 0
#include "esp_err.h"
esp_err_t uart_flush_input(int port);
#include "recovery_main.c"

static const esp_partition_t factory={.type=ESP_PARTITION_TYPE_APP,.subtype=ESP_PARTITION_SUBTYPE_APP_FACTORY,.address=0x10000,.size=0x80000};
static const esp_partition_t app={.type=ESP_PARTITION_TYPE_APP,.subtype=ESP_PARTITION_SUBTYPE_APP_OTA_0,.address=0x90000,.size=0x300000};
static uint8_t flash[2048],stored[sizeof(eg_rec_checkpoint_t)],pending[sizeof(eg_rec_checkpoint_t)];
static size_t stored_len,pending_len,offset,flash_len;
static unsigned begins,commits;
static bool fail_write,fail_commit;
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
{(void)n;assert(!strcmp(k,"checkpoint"));if(!stored_len)return ESP_ERR_NVS_NOT_FOUND;assert(*len>=stored_len);memcpy(out,stored,stored_len);*len=stored_len;return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t n,const char *k,const void *data,size_t len)
{(void)n;assert(!strcmp(k,"checkpoint")&&len<=sizeof(pending));memcpy(pending,data,len);pending_len=len;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t n)
{(void)n;if(fail_commit)return ESP_FAIL;memcpy(stored,pending,pending_len);stored_len=pending_len;commits++;return ESP_OK;}
esp_err_t nvs_flash_init_partition(const char *p){(void)p;return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *k,nvs_open_mode_t mode,nvs_handle_t *n)
{(void)p;(void)k;(void)mode;*n=1;return ESP_OK;}
void nvs_close(nvs_handle_t n){(void)n;}
void esp_restart(void){assert(0);}
esp_err_t eg_rec_sd_mount(void){return ESP_FAIL;}
esp_err_t eg_rec_sd_unmount(void){return ESP_OK;}
esp_err_t uart_driver_install(int p,int r,int t,int q,void *v,int f){(void)p;(void)r;(void)t;(void)q;(void)v;(void)f;return ESP_FAIL;}
int uart_read_bytes(int p,void *d,uint32_t n,TickType_t t){(void)p;(void)d;(void)n;(void)t;return -1;}
esp_err_t uart_driver_delete(int p){(void)p;return ESP_OK;}
esp_err_t uart_flush_input(int p){(void)p;return ESP_OK;}
esp_err_t uart_wait_tx_done(int p,TickType_t t){(void)p;(void)t;return ESP_OK;}

static void put(const char *path,const void *data,size_t n)
{FILE *f=fopen(path,"wb");assert(f);assert(fwrite(data,1,n,f)==n);assert(!fclose(f));}
static void pair(unsigned version,uint8_t m[148],uint8_t image[2048])
{
    memset(m,0,148);memset(image,0,2048);memcpy(m,"EGU1",4);m[4]=1;m[5]=2;m[6]=1;m[9]=8;m[12]=(uint8_t)version;m[84]=0x5a;
    memcpy(m+20,eg_recovery_compatibility,32);
    image[0]=0xe9;image[1]=1;image[23]=1;
#if CONFIG_IDF_TARGET_ESP32S3
    image[12]=9;
#else
    image[12]=18;
#endif
    uint32_t magic=ESP_APP_DESC_MAGIC_WORD;memcpy(image+32,&magic,4);
    snprintf((char *)image+48,32,"%u.0.0",version);
    unsigned got=0;assert(EVP_Digest(image,2048,m+52,&got,EVP_sha256(),NULL)&&got==32);
    put(UPDATE_BIN,image,2048);put(UPDATE_MFT,m,148);
}
int main(void)
{
#ifdef _WIN32
    assert(!_set_fmode(_O_BINARY));
#endif
    assert(!mkdir(EG_REC_SD_ROOT,0700));assert(!mkdir(EG_REC_SD_UPDATE,0700));
    uint8_t m1[148],m2[148],m3[148],img1[2048],img2[2048],img3[2048];
    pair(1,m1,img1);
    assert(sd_install(&factory,&app,1)==ESP_OK&&begins==1&&commits==1&&stored_len==148);
    assert(!memcmp(flash,img1,sizeof(flash)));
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_VERSION&&begins==1);
    pair(2,m2,img2);
    img2[2000]^=1;put(UPDATE_BIN,img2,sizeof(img2));
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_CRC&&begins==1&&commits==1);
    img2[2000]^=1;put(UPDATE_BIN,img2,sizeof(img2));
    fail_commit=true;
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_STATE&&begins==1&&commits==1);
    fail_commit=false;
    /* Backup persists; interruption after checkpoint does not erase its authorization. */
    fail_write=true;
    assert(sd_install(&factory,&app,1)==ESP_FAIL&&begins==2&&commits==2&&stored_len==296);
    fail_write=false;
    assert(!memcmp(stored,m2,148)&&!memcmp(stored+148,m1,148));
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_VERSION&&begins==2);
    put(EG_REC_SD_UPDATE_REQ,"",0);
    assert(sd_install(&factory,&app,1)==ESP_OK&&begins==3&&commits==2&&!memcmp(flash,img2,sizeof(flash)));
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_VERSION&&begins==3);
    /* Restore only exact pinned backup, consume explicit request before erasing. */
    put(EG_REC_SD_RESTORE_REQ,"",0);put(BACKUP_MFT,m2,148);
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_VERSION&&begins==3);
    put(BACKUP_MFT,m1,148);img1[300]^=1;put(BACKUP_BIN,img1,sizeof(img1));
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_CRC&&begins==3);
    img1[300]^=1;put(BACKUP_BIN,img1,sizeof(img1));
    assert(sd_install(&factory,&app,1)==ESP_OK&&begins==4&&commits==2&&!memcmp(flash,img1,sizeof(flash)));
    assert(!memcmp(stored,m2,148)&&!memcmp(stored+148,m1,148));
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_VERSION&&begins==4);
    /* The restored version does not lower the update floor. Newer release
     * can reuse the exact backup, never overwrite another release. */
    pair(3,m3,img3);
    assert(sd_install(&factory,&app,1)==ESP_OK&&begins==5&&commits==3&&!memcmp(flash,img3,sizeof(flash)));
    assert(!memcmp(stored,m3,148)&&!memcmp(stored+148,m1,148));
    /* A different existing backup is not replaced. An invalid signature
     * and conflicting explicit operations also leave flash untouched. */
    pair(4,m2,img2);
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_VERSION&&begins==5&&commits==3);
    m2[84]=0;put(UPDATE_MFT,m2,148);
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_CRC&&begins==5&&commits==3);
    put(EG_REC_SD_RESTORE_REQ,"",0);put(EG_REC_SD_UPDATE_REQ,"",0);
    assert(sd_install(&factory,&app,1)==ESP_ERR_INVALID_ARG&&begins==5&&commits==3);
    assert(!memcmp(flash,img3,sizeof(flash)));
    return 0;
}
