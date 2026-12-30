#include "eg_firmware_sd.h"
#include "eg_ota_single.h"
#include "mbedtls/sha256.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>

#define TEMP "EGSTAGE"
#define UPDATE "EGUPDATE"
#define TEMP_BIN TEMP "/firmware.bin"
#define TEMP_MFT TEMP "/firmware.mft"
#define UPDATE_BIN UPDATE "/firmware.bin"
#define UPDATE_MFT UPDATE "/firmware.mft"
typedef struct {
    eg_storage_t *storage;
    eg_fs_handle_t file;
    uint32_t bytes, written;
    uint8_t owner, volume;
    bool mounted;
} stage_t;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(stage_t)<=20,"SD stage context budget");
#endif
static uint16_t u16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t u32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static esp_err_t absent(stage_t *s,const char *path)
{
    eg_fs_info_t i;
    esp_err_t e=eg_fs_stat(s->storage,s->volume,path,&i);
    return e==ESP_ERR_NOT_FOUND?ESP_OK:e?e:ESP_ERR_INVALID_STATE;
}
static esp_err_t no_conflicts(stage_t *s)
{
    /* Recovery alone rotates verified backups. Stale manual operation
     * markers still require explicit resolution. */
    static const char *const paths[]={"UPDATE.REQ","RESTORE.REQ"};
    for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0]);i++){
        esp_err_t e=absent(s,paths[i]);if(e)return e;
    }
    if(!eg_ota_single_sd_auto_available()){
        esp_err_t e=absent(s,"EGBACKUP");if(e)return e;
        e=absent(s,"EGBACK2");if(e)return e;
    }
    return ESP_OK;
}
static esp_err_t mount_sd(stage_t *s,bool write)
{
    eg_storage_volume_info_t v={0};bool found=false;
    for(size_t i=0;i<EG_STORAGE_VOLUME_LIMIT;i++){
        eg_storage_volume_info_t info;esp_err_t e=eg_storage_volume_info(s->storage,i,&info);
        if(e==ESP_ERR_NOT_FOUND)break;
        if(e)return e;
        if(info.kind!=EG_STORAGE_SDSPI&&info.kind!=EG_STORAGE_SDMMC)continue;
        if(found)return ESP_ERR_INVALID_STATE;
        v=info;found=true;
    }
    if(!found)return ESP_ERR_NOT_SUPPORTED;
    s->volume=v.id;
    if(v.handles||eg_fs_owner_has_handles(s->storage,s->owner)||
       !(v.capabilities&EG_STORAGE_REMOVABLE)||!(v.capabilities&EG_STORAGE_READ)||
       (write&&!(v.capabilities&EG_STORAGE_WRITE)))return ESP_ERR_INVALID_STATE;
    if(v.status.state==EG_VOLUME_MOUNTED)return (!write||v.status.writable)?ESP_OK:ESP_ERR_INVALID_STATE;
    if(v.status.state!=EG_VOLUME_UNMOUNTED)return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_storage_mount(s->storage,s->volume,write);
    if(!e)s->mounted=true;
    return e;
}
static void cleanup(eg_fw_sd_result_t *r,esp_err_t e)
{if(e&&!r->cleanup_error)r->cleanup_error=e;}
static esp_err_t close_file(stage_t *s)
{
    if(!s->file)return ESP_OK;
    eg_fs_handle_t file=s->file;s->file=0;
    return eg_fs_close(s->storage,s->owner,file);
}
static esp_err_t finish(stage_t *s,eg_fw_sd_result_t *r,esp_err_t e)
{
    cleanup(r,close_file(s));
    const eg_volume_status_t *v=eg_storage_status(s->storage,s->volume);
    if(v&&v->state==EG_VOLUME_QUARANTINED)cleanup(r,v->cleanup_error?v->cleanup_error:ESP_ERR_INVALID_STATE);
    else if(s->mounted)cleanup(r,eg_storage_unmount(s->storage,s->volume));
    return e?e:r->cleanup_error;
}
static esp_err_t stat_file(stage_t *s,const char *path,uint32_t bytes)
{
    eg_fs_info_t i;esp_err_t e=eg_fs_stat(s->storage,s->volume,path,&i);
    return e?e:(i.kind==EG_FS_FILE&&i.size==bytes?ESP_OK:ESP_ERR_INVALID_SIZE);
}
static esp_err_t open_read(stage_t *s,const char *path,uint32_t bytes)
{
    esp_err_t e=stat_file(s,path,bytes);if(e)return e;
    return eg_fs_open(s->storage,s->owner,s->volume,path,EG_FS_OPEN_READ,&s->file);
}
static esp_err_t open_write(stage_t *s,const char *path)
{
    return eg_fs_open(s->storage,s->owner,s->volume,path,
        EG_FS_OPEN_WRITE|EG_FS_OPEN_CREATE|EG_FS_OPEN_EXCLUSIVE,&s->file);
}
static esp_err_t read_exact(stage_t *s,uint8_t *p,size_t n)
{
    while(n){size_t got=0;esp_err_t e=eg_fs_read(s->storage,s->owner,s->file,p,n,&got);
        if(e)return e;
        if(!got||got>n)return ESP_ERR_INVALID_SIZE;
        p+=got;n-=got;}
    return ESP_OK;
}
static esp_err_t write_exact(stage_t *s,const uint8_t *p,size_t n)
{
    while(n){size_t put=0;esp_err_t e=eg_fs_write(s->storage,s->owner,s->file,p,n,&put);
        if(e)return e;
        if(!put||put>n)return ESP_ERR_INVALID_SIZE;
        p+=put;n-=put;}
    return ESP_OK;
}
static esp_err_t append(void *ctx,const uint8_t *p,size_t n)
{
    stage_t *s=ctx;
    if(!p||!n||n>EG_FW_SD_CHUNK||s->written>s->bytes||n>s->bytes-s->written)return ESP_ERR_INVALID_SIZE;
    esp_err_t e=write_exact(s,p,n);
    if(!e)s->written+=(uint32_t)n;
    return e;
}
static bool image_header(const uint8_t *p,const uint8_t *m)
{
#if CONFIG_IDF_TARGET_ESP32S3
    const uint16_t chip=9;
#elif CONFIG_IDF_TARGET_ESP32P4
    const uint16_t chip=18;
#else
#error "Unsupported recovery firmware target"
#endif
    if(p[0]!=0xe9||!p[1]||p[1]>16||p[23]!=1||u16(p+12)!=chip||u32(p+32)!=0xabcd5432u)return false;
    char version[32];
    int n=snprintf(version,sizeof(version),"%u.%u.%u",(unsigned)u16(m+12),(unsigned)u16(m+14),(unsigned)u16(m+16));
    return n>0&&(size_t)n<sizeof(version)&&!memcmp(p+48,version,(size_t)n+1);
}
static bool manifest_shape(const uint8_t *m)
{
    uint32_t bytes=u32(m+8);
    return !memcmp(m,"EGU1",4)&&m[4]==1&&m[5]==2&&m[6]==1&&!m[7]&&!m[18]&&!m[19]&&
        bytes>=80&&bytes<=0x300000u&&!(bytes%16);
}
static esp_err_t verify_image(stage_t *s,const char *path,const uint8_t *m,uint8_t *scratch,eg_fw_sd_result_t *r)
{
    uint32_t bytes=u32(m+8);esp_err_t e=open_read(s,path,bytes);
    if(e)return e;
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    if(mbedtls_sha256_starts(&hash,0))e=ESP_FAIL;
    for(uint32_t off=0;!e&&off<bytes;){
        size_t n=bytes-off;if(n>EG_FW_SD_CHUNK)n=EG_FW_SD_CHUNK;
        e=read_exact(s,scratch,n);
        if(!e&&!off&&!image_header(scratch,m))e=ESP_ERR_INVALID_VERSION;
        if(!e&&mbedtls_sha256_update(&hash,scratch,n))e=ESP_FAIL;
        off+=(uint32_t)n;
    }
    uint8_t digest[32];
    if(!e&&(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,m+52,32)))e=ESP_ERR_INVALID_CRC;
    mbedtls_sha256_free(&hash);
    cleanup(r,close_file(s));
    if(!e)e=r->cleanup_error;
    return e?e:stat_file(s,path,bytes);
}
static esp_err_t read_manifest(stage_t *s,const char *path,uint8_t *m,eg_fw_sd_result_t *r)
{
    esp_err_t e=open_read(s,path,EG_FW_SD_MANIFEST);
    if(!e)e=read_exact(s,m,EG_FW_SD_MANIFEST);
    cleanup(r,close_file(s));
    return e?e:r->cleanup_error;
}
static void remove_owned(stage_t *s,const char *path,eg_fw_sd_result_t *r)
{
    const eg_volume_status_t *v=eg_storage_status(s->storage,s->volume);
    if(!v||v->state!=EG_VOLUME_MOUNTED)return;
    eg_fs_info_t info;esp_err_t e=eg_fs_stat(s->storage,s->volume,path,&info);
    if(!e)e=eg_fs_remove(s->storage,s->volume,path);
    if(e!=ESP_ERR_NOT_FOUND)cleanup(r,e);
}
esp_err_t eg_firmware_sd_stage(eg_storage_t *storage,uint8_t owner,const uint8_t m[EG_FW_SD_MANIFEST],
    eg_fw_sd_admit_t admit,eg_fw_sd_stream_t stream,void *ctx,uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_result_t *r)
{
    if(!r)return ESP_ERR_INVALID_ARG;
    *r=(eg_fw_sd_result_t){0};
    if(!storage||owner==EG_STORAGE_NO_OWNER||!m||!admit||!stream||!scratch||!manifest_shape(m))return ESP_ERR_INVALID_ARG;
    esp_err_t e=admit(m);if(e)return e;
    stage_t s={.storage=storage,.owner=owner,.volume=EG_STORAGE_NO_VOLUME,.bytes=u32(m+8)};
    bool created=false;
    e=mount_sd(&s,true);
    if(!e)e=no_conflicts(&s);
    if(!e)e=absent(&s,UPDATE);
    if(!e)e=absent(&s,TEMP);
    if(!e){e=eg_fs_mkdir(storage,s.volume,TEMP);created=!e;}
    if(!e)e=open_write(&s,TEMP_BIN);
    if(!e)e=stream(ctx,s.bytes,scratch,append,&s);
    r->bytes=s.written;
    if(!e&&s.written!=s.bytes)e=ESP_ERR_INVALID_SIZE;
    cleanup(r,close_file(&s));if(!e)e=r->cleanup_error;
    if(!e)e=verify_image(&s,TEMP_BIN,m,scratch,r);
    if(!e)e=open_write(&s,TEMP_MFT);
    if(!e)e=write_exact(&s,m,EG_FW_SD_MANIFEST);
    cleanup(r,close_file(&s));if(!e)e=r->cleanup_error;
    uint8_t disk[EG_FW_SD_MANIFEST];
    if(!e)e=read_manifest(&s,TEMP_MFT,disk,r);
    if(!e&&memcmp(disk,m,sizeof(disk)))e=ESP_ERR_INVALID_CRC;
    if(!e)e=no_conflicts(&s);
    if(!e)e=absent(&s,UPDATE);
    if(!e){e=eg_fs_rename(storage,s.volume,TEMP,UPDATE);r->published=!e;}
    if(e&&created&&!r->cleanup_error){
        remove_owned(&s,TEMP_MFT,r);remove_owned(&s,TEMP_BIN,r);remove_owned(&s,TEMP,r);
    }
    return finish(&s,r,e);
}
esp_err_t eg_firmware_sd_verify(eg_storage_t *storage,uint8_t owner,eg_fw_sd_admit_t admit,
    uint8_t scratch[EG_FW_SD_CHUNK],eg_fw_sd_result_t *r)
{
    if(!r)return ESP_ERR_INVALID_ARG;
    *r=(eg_fw_sd_result_t){0};
    if(!storage||owner==EG_STORAGE_NO_OWNER||!admit||!scratch)return ESP_ERR_INVALID_ARG;
    stage_t s={.storage=storage,.owner=owner,.volume=EG_STORAGE_NO_VOLUME};
    esp_err_t e=mount_sd(&s,false);
    if(!e)e=no_conflicts(&s);
    uint8_t m[EG_FW_SD_MANIFEST];
    if(!e)e=read_manifest(&s,UPDATE_MFT,m,r);
    if(!e&&!manifest_shape(m))e=ESP_ERR_INVALID_VERSION;
    if(!e)e=admit(m);
    if(!e)e=verify_image(&s,UPDATE_BIN,m,scratch,r);
    if(!e){r->bytes=u32(m+8);r->published=true;}
    return finish(&s,r,e);
}
