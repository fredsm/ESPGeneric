#include "eg_ota_local.h"
#ifdef EG_LIMIT_OTA_MAX
#define EXPECTED_CHUNK 512u
#else
#define EXPECTED_CHUNK EG_OTA_STREAM_BUFFER_BYTES
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define OWNER 23
#define OTHER 4
#define VOL 5
#define IMAGE 2064u
enum {GOOD, MF_SIZE, MF_TRUNC, MF_TRAIL, MF_CLOSE, MF_OPEN_PARTIAL,
      BAD_SIG, IMAGE_DIR, IMAGE_SIZE, IMAGE_SEEK, IMAGE_OPEN_PARTIAL,
      IMAGE_TRUNC, IMAGE_TRAIL, IMAGE_READ_ERR, IMAGE_CLOSE,
      IMAGE_BAD_COUNT, WRITE_FAIL, FINISH_FAIL, OTA_QUARANTINE, BEGIN_QUARANTINE};
static unsigned fault,begins,writes,finishes,cancels,manifest_opens,image_opens,closes;
static uint32_t held;
static unsigned positions[4];
static eg_ota_t ota;
static eg_ota_progress_t progress;
static eg_storage_t storage;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static bool mounted;
static uint8_t scratch[EG_OTA_STREAM_BUFFER_BYTES];

bool eg_ota_status(const eg_ota_t *o,eg_ota_status_t *out)
{assert(o==&ota);*out=(eg_ota_status_t){.slot_bytes=EG_OTA_SLOT_BYTES};return true;}
bool eg_ota_progress(const eg_ota_t *o,eg_ota_progress_t *out)
{assert(o==&ota);*out=progress;return true;}
esp_err_t eg_ota_begin(eg_ota_t *o,const uint8_t *manifest,size_t n,uint32_t *token)
{
    assert(o==&ota&&!(held&2u)&&!(held&4u));++begins;*token=0;
    if(fault==BEGIN_QUARANTINE){progress.state=EG_OTA_QUARANTINED;progress.cleanup_error=ESP_FAIL;return ESP_ERR_INVALID_STATE;}
    if(fault==BAD_SIG||n!=EG_OTA_MANIFEST_BYTES||manifest[0]!=7)return ESP_ERR_INVALID_CRC;
    *token=42;progress=(eg_ota_progress_t){.token=42,.image_bytes=IMAGE,.state=EG_OTA_WRITING};return ESP_OK;
}
esp_err_t eg_ota_write(eg_ota_t *o,uint32_t token,uint32_t offset,const void *p,size_t len)
{
    assert(o==&ota&&token==42&&offset==progress.written_bytes&&p==scratch&&len%16==0&&len<=EXPECTED_CHUNK);
    ++writes;if(fault==WRITE_FAIL)return ESP_FAIL;
    if(fault==OTA_QUARANTINE){progress.state=EG_OTA_QUARANTINED;progress.cleanup_error=ESP_FAIL;return ESP_FAIL;}
    progress.written_bytes+=(uint32_t)len;return ESP_OK;
}
esp_err_t eg_ota_finish(eg_ota_t *o,uint32_t token)
{
    assert(o==&ota&&token==42&&progress.written_bytes==IMAGE&&!(held&4u));++finishes;
    if(fault==FINISH_FAIL){progress.state=EG_OTA_FAILED;return ESP_ERR_INVALID_CRC;}
    progress.state=EG_OTA_STAGED;return ESP_OK;
}
esp_err_t eg_ota_cancel(eg_ota_t *o,uint32_t token)
{assert(o==&ota&&token==42&&progress.state==EG_OTA_WRITING);++cancels;progress.state=EG_OTA_CANCELLED;return ESP_OK;}

static esp_err_t mount_cb(void *ctx,bool writable)
{(void)ctx;assert(!writable&&!mounted);mounted=true;return ESP_OK;}
static esp_err_t unmount_cb(void *ctx)
{(void)ctx;assert(mounted&&!held);mounted=false;return ESP_OK;}
static unsigned id(const char *path)
{if(!strcmp(path,"release.manifest"))return 1;if(!strcmp(path,"firmware.bin"))return 2;return 3;}
static unsigned length(unsigned k)
{return k==1?EG_OTA_MANIFEST_BYTES:k==2?IMAGE:10;}
static esp_err_t stat_cb(void *ctx,const char *path,eg_fs_info_t *i)
{
    (void)ctx;unsigned k=id(path);assert(mounted&&storage.busy);
    *i=(eg_fs_info_t){.kind=EG_FS_FILE,.size=length(k)};
    if((k==1&&fault==MF_SIZE)||(k==2&&fault==IMAGE_SIZE))--i->size;
    if(k==2&&fault==IMAGE_DIR)i->kind=EG_FS_DIRECTORY;
    return ESP_OK;
}
static esp_err_t open_cb(void *ctx,const char *path,uint8_t mode,uintptr_t *native)
{
    (void)ctx;unsigned k=id(path);assert(mounted&&storage.busy&&mode==EG_FS_OPEN_READ);
    assert(!(held&(1u<<k)));held|=1u<<k;positions[k]=0;*native=k;
    if(k==1)++manifest_opens;
    if(k==2){++image_opens;assert(begins==1&&progress.state==EG_OTA_WRITING&&!(held&2u));}
    if((k==1&&fault==MF_OPEN_PARTIAL)||(k==2&&fault==IMAGE_OPEN_PARTIAL))return ESP_ERR_NOT_FOUND;
    return ESP_OK;
}
static esp_err_t close_cb(void *ctx,uintptr_t k)
{
    (void)ctx;assert(mounted&&storage.busy&&(held&(1u<<k)));++closes;
    if((k==1&&(fault==MF_CLOSE||fault==MF_OPEN_PARTIAL))||
       (k==2&&(fault==IMAGE_CLOSE||fault==IMAGE_OPEN_PARTIAL)))return ESP_FAIL;
    held&=~(1u<<k);return ESP_OK;
}
static esp_err_t read_cb(void *ctx,uintptr_t k,void *b,size_t n,size_t *got)
{
    (void)ctx;assert(mounted&&storage.busy&&(held&(1u<<k))&&n<=1024);
    size_t total=length((unsigned)k);
    if((k==1&&fault==MF_TRUNC)||(k==2&&fault==IMAGE_TRUNC))--total;
    if((k==1&&fault==MF_TRAIL)||(k==2&&fault==IMAGE_TRAIL))++total;
    size_t rem=positions[k]<total?total-positions[k]:0;
    if(n>rem)n=rem;
    if(n>37)n=37;
    memset(b,7,n);positions[k]+=(unsigned)n;*got=n;
    if(k==2&&fault==IMAGE_BAD_COUNT)*got=4097;
    if(k==2&&fault==IMAGE_READ_ERR)return ESP_FAIL;
    return ESP_OK;
}
static esp_err_t seek_cb(void *ctx,uintptr_t k,int64_t offset,eg_fs_whence_t whence,uint64_t *pos)
{
    (void)ctx;assert(mounted&&storage.busy&&(held&(1u<<k))&&!offset);
    positions[k]=whence==EG_FS_SEEK_END?length((unsigned)k):0;
    *pos=positions[k];if(k==2&&fault==IMAGE_SEEK&&whence==EG_FS_SEEK_END)--*pos;
    return ESP_OK;
}
static esp_err_t dir_open(void *ctx,const char *p,uintptr_t *n){(void)ctx;(void)p;(void)n;return ESP_ERR_NOT_SUPPORTED;}
static esp_err_t dir_next(void *ctx,uintptr_t n,eg_fs_dirent_t *e,bool *end){(void)ctx;(void)n;(void)e;(void)end;return ESP_ERR_NOT_SUPPORTED;}
static const eg_storage_ops_t volume_ops={mount_cb,unmount_cb};
static const eg_fs_ops_t fs={.file_open=open_cb,.file_close=close_cb,.read=read_cb,.seek=seek_cb,
 .dir_open=dir_open,.dir_close=close_cb,.dir_next=dir_next,.stat=stat_cb};
static eg_storage_provider_t provider={.ops=&volume_ops,.id=VOL,.kind=EG_STORAGE_FLASH,.capabilities=EG_STORAGE_READ,.filesystem=&fs};

static void reset(unsigned f, unsigned kind,bool mount)
{
    fault=f;begins=writes=finishes=cancels=manifest_opens=image_opens=closes=0;held=0;mounted=false;
    progress=(eg_ota_progress_t){0};storage=(eg_storage_t){0};caps=(eg_capabilities_t){.compiled=EG_CAP_STORAGE};
    eg_events_init(&events);provider.kind=(uint8_t)kind;
    assert(!eg_storage_init(&storage,&provider,1,&caps,&events));
    if(mount)assert(!eg_storage_mount(&storage,VOL,false));
}
static esp_err_t install(eg_ota_stream_result_t *r)
{return eg_ota_local_install(&ota,&storage,OWNER,VOL,"release.manifest","firmware.bin",scratch,sizeof(scratch),r);}

static unsigned generic_opens,generic_closes,generic_pos;
static esp_err_t generic_open(void *ctx,uint32_t n)
{(void)ctx;assert(n==IMAGE);++generic_opens;return fault==IMAGE_OPEN_PARTIAL?ESP_FAIL:ESP_OK;}
static esp_err_t generic_read(void *ctx,void *b,size_t n,size_t *got)
{
    (void)ctx;
    if(fault==IMAGE_BAD_COUNT){*got=n+1;return ESP_OK;}
    size_t rem=IMAGE-generic_pos;if(n>rem)n=rem;if(n>53)n=53;
    memset(b,7,n);generic_pos+=(unsigned)n;*got=n;return ESP_OK;
}
static esp_err_t generic_close(void *ctx){(void)ctx;++generic_closes;return fault==IMAGE_CLOSE?ESP_FAIL:ESP_OK;}

int main(void)
{
    for(unsigned kind=EG_STORAGE_FLASH;kind<=EG_STORAGE_SDMMC;++kind){
        for(unsigned f=GOOD;f<=BEGIN_QUARANTINE;++f){
            reset(f,kind,true);eg_ota_stream_result_t r;eg_fs_handle_t other;
            assert(!eg_fs_open(&storage,OTHER,VOL,"other",EG_FS_OPEN_READ,&other));
            esp_err_t e=install(&r);assert(e==r.error&&(held&8u)&&eg_fs_owner_has_handles(&storage,OTHER));
            if(!f){
                assert(!e&&progress.state==EG_OTA_STAGED&&r.written_bytes==IMAGE&&writes==(IMAGE+EXPECTED_CHUNK-1)/EXPECTED_CHUNK&&finishes==1&&
                    manifest_opens==1&&image_opens==1&&!cancels&&!eg_fs_owner_has_handles(&storage,OWNER));
            }else{
                assert(e&&progress.state!=EG_OTA_STAGED);
                if(f<=BAD_SIG||f==BEGIN_QUARANTINE)assert(!image_opens&&!writes);
                if(f>=IMAGE_DIR&&f<=IMAGE_OPEN_PARTIAL)assert(!writes);
                if(f==IMAGE_CLOSE||f==MF_CLOSE||f==MF_OPEN_PARTIAL||f==IMAGE_OPEN_PARTIAL||f==OTA_QUARANTINE||f==BEGIN_QUARANTINE)
                    assert(r.cleanup_error==ESP_FAIL);
                if(f==IMAGE_CLOSE)assert(cancels==1&&!finishes);
                if(f==IMAGE_OPEN_PARTIAL)assert(r.error==ESP_ERR_NOT_FOUND);
            }
            const eg_volume_status_t *v=eg_storage_status(&storage,VOL);
            if(v->state==EG_VOLUME_MOUNTED){
                assert(!eg_fs_owner_has_handles(&storage,OWNER));assert(!eg_fs_close(&storage,OTHER,other));
                assert(!eg_storage_unmount(&storage,VOL));
            }else{
                assert(v->state==EG_VOLUME_QUARANTINED&&r.cleanup_error);
                unsigned before=closes;assert(install(&r)&&closes==before);
            }
        }
        eg_ota_stream_result_t r;
        reset(GOOD,kind,false);assert(install(&r)&&!manifest_opens);
        reset(GOOD,kind,true);assert(eg_ota_local_install(&ota,&storage,OWNER,VOL,"../bad","firmware.bin",scratch,sizeof(scratch),&r)&&!manifest_opens);
        reset(GOOD,kind,true);eg_fs_handle_t h;
        assert(!eg_fs_open(&storage,OWNER,VOL,"other",EG_FS_OPEN_READ,&h));
        assert(install(&r)&&!manifest_opens);assert(!eg_fs_close(&storage,OWNER,h));
        reset(GOOD,kind,true);events.dispatching=true;assert(install(&r)&&!manifest_opens);
        reset(GOOD,kind,true);progress.state=EG_OTA_WRITING;assert(install(&r)&&!manifest_opens);
        reset(GOOD,kind,true);assert(eg_ota_local_install(&ota,&storage,OWNER,VOL,"release.manifest","firmware.bin",scratch,10,&r)&&!manifest_opens);
    }
    const eg_ota_stream_source_t source={generic_open,generic_read,generic_close,NULL};
    const unsigned faults[]={GOOD,BAD_SIG,IMAGE_OPEN_PARTIAL,IMAGE_BAD_COUNT,IMAGE_CLOSE,WRITE_FAIL,BEGIN_QUARANTINE};
    uint8_t manifest[EG_OTA_MANIFEST_BYTES]={7};
    for(unsigned i=0;i<sizeof(faults)/sizeof(faults[0]);++i){
        reset(faults[i],EG_STORAGE_FLASH,false);generic_pos=generic_opens=generic_closes=0;
        eg_ota_stream_result_t r;
        esp_err_t e=eg_ota_stream_install(&ota,manifest,sizeof(manifest),&source,scratch,sizeof(scratch),&r);
        assert(e==r.error&&generic_opens==generic_closes);
        if(!fault)assert(!e&&progress.state==EG_OTA_STAGED);
        else {assert(e);if(fault==BAD_SIG||fault==BEGIN_QUARANTINE)assert(!generic_opens);else assert(generic_opens==1);}
    }
    puts("Local OTA and source lifecycle passed");return 0;
}
