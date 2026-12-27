/* Both removable providers use this same diskio adapter. This harness
 * uses two independent card contexts and real adapter/FAT lifecycle code;
 * no native host, FAT on-disk parsing or physical media. */
#include "eg_storage_sd_media.h"
#include "flash_sdk.h"
#include <assert.h>
#include <string.h>

static eg_sd_media_t a=EG_SD_MEDIA_INIT, b=EG_SD_MEDIA_INIT, foreign=EG_SD_MEDIA_INIT;
static sdmmc_card_t ca={.csd={.capacity=1024,.sector_size=512},.is_mem=true};
static sdmmc_card_t cb={.csd={.capacity=2048,.sector_size=512},.is_mem=true};
static const ff_diskio_impl_t *disk[FF_VOLUMES];
static FATFS *fs[FF_VOLUMES];
static bool owned_a=true, owned_b=true, fail_a, blank_b, fail_detach_b;
static unsigned writes[2], reads[2];
static uint8_t data[2][512];

static int card_index(const sdmmc_card_t *c)
{ assert(c==&ca || c==&cb); return c==&ca?0:1; }
static bool owns(const eg_sd_media_t *m)
{ return m==&a ? owned_a : m==&b ? owned_b : true; }
esp_err_t sdmmc_get_status(sdmmc_card_t *c)
{ (void)card_index(c); return ESP_OK; }
esp_err_t sdmmc_read_sectors(sdmmc_card_t *c,void *p,size_t sector,size_t count)
{
    int i=card_index(c);
    assert(sector==0 && count==1); ++reads[i];
    if (!i && fail_a) return ESP_FAIL;
    memcpy(p,data[i],512); return ESP_OK;
}
esp_err_t sdmmc_write_sectors(sdmmc_card_t *c,const void *p,size_t sector,size_t count)
{
    int i=card_index(c);
    assert(sector==0 && count==1); ++writes[i];
    memcpy(data[i],p,512); return ESP_OK;
}
esp_err_t ff_diskio_get_drive(BYTE *d)
{
    for (BYTE i=0;i<FF_VOLUMES;++i)
        if (!disk[i]) { *d=i; return ESP_OK; }
    return ESP_ERR_NOT_FOUND;
}
void ff_diskio_register(BYTE d,const ff_diskio_impl_t *ops)
{ assert(d<FF_VOLUMES && !disk[d] && ops); disk[d]=ops; }
void ff_diskio_unregister(BYTE d)
{ assert(d<FF_VOLUMES && disk[d] && !fs[d]); disk[d]=NULL; }
FRESULT f_mount(FATFS *f,const char *p,BYTE opt)
{
    assert(p[0]>='0' && p[0]<'0'+FF_VOLUMES && p[1]==':' && !p[2]);
    BYTE d=(BYTE)(p[0]-'0'); assert(disk[d]);
    if (!f) {
        assert(fs[d] && !opt);
        if (d==1 && fail_detach_b) return FR_DISK_ERR;
        fs[d]=NULL; return FR_OK;
    }
    assert(!fs[d] && opt==1); fs[d]=f;
    if (disk[d]->init(d)&STA_NOINIT) return FR_NOT_READY;
    return d==1 && blank_b ? FR_NO_FILESYSTEM : FR_OK;
}
FRESULT f_mkfs(const char *p,const MKFS_PARM *o,void *b,UINT n)
{ (void)p;(void)o;(void)b;(void)n; assert(0); return FR_INT_ERR; }
FRESULT f_open(FIL *f,const char *p,BYTE mode)
{ (void)f;(void)p;(void)mode; return FR_DENIED; }
FRESULT f_close(FIL *f) { (void)f; return FR_DENIED; }
FRESULT f_read(FIL *f,void *p,UINT n,UINT *done)
{ (void)f;(void)p;(void)n;*done=0; return FR_DENIED; }
FRESULT f_write(FIL *f,const void *p,UINT n,UINT *done)
{ (void)f;(void)p;(void)n;*done=0; return FR_DENIED; }
FRESULT f_lseek(FIL *f,FSIZE_t pos) { (void)f;(void)pos; return FR_DENIED; }
FRESULT f_truncate(FIL *f) { (void)f; return FR_DENIED; }
FRESULT f_opendir(FF_DIR *d,const char *p) { (void)d;(void)p; return FR_DENIED; }
FRESULT f_closedir(FF_DIR *d) { (void)d; return FR_DENIED; }
FRESULT f_readdir(FF_DIR *d,FILINFO *i) { (void)d;(void)i; return FR_DENIED; }
FRESULT f_stat(const char *p,FILINFO *i) { (void)p;(void)i;return FR_DENIED; }
FRESULT f_mkdir(const char *p) { (void)p;return FR_DENIED; }
FRESULT f_unlink(const char *p) { (void)p;return FR_DENIED; }
FRESULT f_rename(const char *p,const char *q) { (void)p;(void)q;return FR_DENIED; }

int main(void)
{
    a.card=&ca; b.card=&cb; foreign.card=&ca;
    memset(data[0],0xa5,512); memset(data[1],0x5a,512);
    assert(eg_sd_media_supported(&a) && eg_sd_media_supported(&b));
    ca.csd.capacity=-1; assert(!eg_sd_media_supported(&a)); ca.csd.capacity=1024;
    ca.is_mmc=true; assert(!eg_sd_media_supported(&a)); ca.is_mmc=false;
    ca.csd.sector_size=4096; assert(!eg_sd_media_supported(&a)); ca.csd.sector_size=512;
    assert(ff_diskio_get_drive(&a.fat.drive)==ESP_OK && a.fat.drive==0);
    assert(eg_sd_media_mount(&a,true,owns)==ESP_OK);
    const ff_diskio_impl_t *ops=disk[0];
    foreign.fat.drive=0;
    assert(eg_sd_media_mount(&foreign,true,owns)==ESP_ERR_INVALID_STATE);
    assert(eg_sd_media_detach(&foreign)==ESP_OK && disk[0]==ops && a.fat.mounted);
    assert(ff_diskio_get_drive(&b.fat.drive)==ESP_OK && b.fat.drive==1);
    /* Simulate foreign native registration between transport preflight and
     * mount; adapter may not overwrite it. */
    ff_diskio_register(1,ops);
    assert(eg_sd_media_mount(&b,false,owns)==ESP_ERR_INVALID_STATE && !b.registered);
    ff_diskio_unregister(1);
    blank_b=true;
    assert(eg_sd_media_mount(&b,false,owns)==ESP_ERR_NOT_FOUND && b.registered);
    assert(eg_sd_media_detach(&b)==ESP_OK && disk[0] && !disk[1]);
    blank_b=false;
    assert(ff_diskio_get_drive(&b.fat.drive)==ESP_OK);
    assert(eg_sd_media_mount(&b,false,owns)==ESP_OK && disk[1]==ops);
    DWORD capacity=0;
    assert(ops->ioctl(0,GET_SECTOR_COUNT,&capacity)==RES_OK && capacity==1024);
    assert(ops->ioctl(1,GET_SECTOR_COUNT,&capacity)==RES_OK && capacity==2048);
    assert(ops->status(0)==0 && ops->status(1)==STA_PROTECT && ops->status(2)==STA_NOINIT);
    uint8_t out[512];
    assert(ops->read(0,out,0,1)==RES_OK && out[0]==0xa5);
    assert(ops->read(1,out,0,1)==RES_OK && out[0]==0x5a);
    assert(ops->write(1,out,0,1)==RES_WRPRT && !writes[1]);
    assert(ops->write(0,out,0,1)==RES_OK && writes[0]==1 && data[0][0]==0x5a);
    assert(ops->read(0,out,1023,2)==RES_PARERR);
    assert(ops->read(0,out,UINT32_MAX,1)==RES_PARERR);
    fail_a=true; assert(ops->read(0,out,0,1)==RES_ERROR);
    fail_a=false; assert(ops->read(0,out,0,1)==RES_NOTRDY && reads[0]==2);
    assert(ops->read(1,out,0,1)==RES_OK && reads[1]==2);
    assert(eg_sd_media_detach(&a)==ESP_OK && !disk[0] && disk[1]==ops);
    assert(ff_diskio_get_drive(&a.fat.drive)==ESP_OK && a.fat.drive==0);
    assert(eg_sd_media_mount(&a,true,owns)==ESP_OK);
    owned_a=false; assert(ops->status(0)==STA_NOINIT);
    owned_a=true; assert(ops->status(0)==STA_NOINIT && a.fat.io_failed);
    assert(ops->status(1)==STA_PROTECT);
    assert(eg_sd_media_detach(&a)==ESP_OK);
    fail_detach_b=true;
    assert(eg_sd_media_detach(&b)==ESP_FAIL && b.registered && disk[1]==ops && b.fat.fs);
    assert(ops->status(1)==STA_NOINIT);
    /* Direct test may release simulated resources. Production manager never
     * retries a quarantined provider in the same boot. */
    fail_detach_b=false;
    assert(eg_sd_media_detach(&b)==ESP_OK && !disk[1] && !fs[1]);
    return 0;
}
