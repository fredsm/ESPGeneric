#include "eg_firmware_sd.h"
#include "mbedtls/sha256.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define IMAGE 2064u
enum {GOOD, BAD_SIG, SHORT_STREAM, STREAM_FAIL, BAD_HASH, BAD_HEADER, FAIL_WRITE, FAIL_READ, FAIL_CLOSE, FAIL_RENAME, FAIL_UNMOUNT, FAIL_MOUNT};
static unsigned fault,mounts,unmounts,opens,closes,streams,renames;
static bool temp,update,backup,marker,other_handle,multiple,no_sd,auto_recovery=true;
bool eg_ota_single_sd_auto_available(void){return auto_recovery;}
static uint8_t image[IMAGE],manifest[148],disk_image[IMAGE],disk_manifest[148];
static size_t bin_size,mft_size,pos;
static eg_storage_t storage;
static eg_volume_status_t status;
static unsigned opened;
static bool writable;
static void reset(unsigned f)
{
    fault=f;mounts=unmounts=opens=closes=streams=renames=0;
    temp=update=backup=marker=other_handle=multiple=no_sd=false;
    bin_size=mft_size=pos=opened=0;writable=false;
    status=(eg_volume_status_t){.state=EG_VOLUME_UNMOUNTED};
    memset(image,0x55,sizeof(image));image[0]=0xe9;image[1]=1;image[23]=1;
#if CONFIG_IDF_TARGET_ESP32S3
    image[12]=9;
#else
    image[12]=18;
#endif
    image[13]=0;image[32]=0x32;image[33]=0x54;image[34]=0xcd;image[35]=0xab;
    memcpy(image+48,"2.0.0",6);
    if(f==BAD_HEADER)image[0]=0;
    memset(manifest,0,sizeof(manifest));memcpy(manifest,"EGU1",4);manifest[4]=1;manifest[5]=2;manifest[6]=1;
    manifest[8]=IMAGE&255;manifest[9]=IMAGE>>8;manifest[12]=2;manifest[84]=1;
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    assert(!mbedtls_sha256_starts(&hash,0)&&!mbedtls_sha256_update(&hash,image,sizeof(image))&&!mbedtls_sha256_finish(&hash,manifest+52));
    mbedtls_sha256_free(&hash);
    if(f==BAD_HASH)manifest[52]^=1;
}
const eg_volume_status_t *eg_storage_status(const eg_storage_t *s,uint8_t id)
{assert(s==&storage);return id==2?&status:NULL;}
esp_err_t eg_storage_volume_info(const eg_storage_t *s,size_t i,eg_storage_volume_info_t *v)
{
    assert(s==&storage);if(no_sd||i>1||(!multiple&&i))return ESP_ERR_NOT_FOUND;
    *v=(eg_storage_volume_info_t){.id=(uint8_t)(2+i),.kind=i?EG_STORAGE_SDMMC:EG_STORAGE_SDSPI,
        .capabilities=EG_STORAGE_READ|EG_STORAGE_WRITE|EG_STORAGE_REMOVABLE,.status=status,.handles=(other_handle||opened)?1:0};
    return ESP_OK;
}
bool eg_fs_owner_has_handles(const eg_storage_t *s,uint8_t owner){assert(s==&storage&&owner==23);return opened!=0;}
esp_err_t eg_storage_mount(eg_storage_t *s,uint8_t id,bool write)
{
    assert(s==&storage&&id==2&&status.state==EG_VOLUME_UNMOUNTED);++mounts;
    if(fault==FAIL_MOUNT)return ESP_FAIL;
    status=(eg_volume_status_t){.state=EG_VOLUME_MOUNTED,.writable=write};return ESP_OK;
}
esp_err_t eg_storage_unmount(eg_storage_t *s,uint8_t id)
{
    assert(s==&storage&&id==2&&status.state==EG_VOLUME_MOUNTED&&!opened);++unmounts;
    if(fault==FAIL_UNMOUNT){status.state=EG_VOLUME_QUARANTINED;status.cleanup_error=ESP_FAIL;return ESP_FAIL;}
    status.state=EG_VOLUME_UNMOUNTED;return ESP_OK;
}
static void mounted(eg_storage_t *s,uint8_t id){assert(s==&storage&&id==2&&status.state==EG_VOLUME_MOUNTED);}
static unsigned path_type(const char *p)
{
    if(!strcmp(p,"EGSTAGE/firmware.bin"))return temp?1:0;
    if(!strcmp(p,"EGSTAGE/firmware.mft"))return temp?2:0;
    if(!strcmp(p,"EGUPDATE/firmware.bin"))return update?1:0;
    if(!strcmp(p,"EGUPDATE/firmware.mft"))return update?2:0;
    return 0;
}
esp_err_t eg_fs_stat(eg_storage_t *s,uint8_t id,const char *p,eg_fs_info_t *i)
{
    mounted(s,id);
    if((temp&&!strcmp(p,"EGSTAGE"))||(update&&!strcmp(p,"EGUPDATE"))||(backup&&!strcmp(p,"EGBACKUP"))){
        *i=(eg_fs_info_t){.kind=EG_FS_DIRECTORY};return ESP_OK;}
    if(marker&&!strcmp(p,"RESTORE.REQ")){*i=(eg_fs_info_t){.kind=EG_FS_FILE};return ESP_OK;}
    unsigned t=path_type(p);size_t size=t==1?bin_size:t==2?mft_size:0;
    if(!size)return ESP_ERR_NOT_FOUND;
    *i=(eg_fs_info_t){.kind=EG_FS_FILE,.size=size};return ESP_OK;
}
esp_err_t eg_fs_mkdir(eg_storage_t *s,uint8_t id,const char *p)
{mounted(s,id);assert(status.writable&&!strcmp(p,"EGSTAGE")&&!temp&&!update);temp=true;return ESP_OK;}
esp_err_t eg_fs_remove(eg_storage_t *s,uint8_t id,const char *p)
{
    mounted(s,id);assert(status.writable&&temp&&!update);
    if(!strcmp(p,"EGSTAGE/firmware.mft"))mft_size=0;
    else if(!strcmp(p,"EGSTAGE/firmware.bin"))bin_size=0;
    else {assert(!strcmp(p,"EGSTAGE")&&!bin_size&&!mft_size);temp=false;}
    return ESP_OK;
}
esp_err_t eg_fs_rename(eg_storage_t *s,uint8_t id,const char *a,const char *b)
{
    mounted(s,id);assert(status.writable&&!opened&&temp&&!update&&!strcmp(a,"EGSTAGE")&&!strcmp(b,"EGUPDATE"));
    assert(bin_size==IMAGE&&mft_size==148&&!memcmp(disk_manifest,manifest,148));
    if(fault==FAIL_RENAME)return ESP_FAIL;
    ++renames;temp=false;update=true;return ESP_OK;
}
esp_err_t eg_fs_open(eg_storage_t *s,uint8_t owner,uint8_t id,const char *p,uint8_t mode,eg_fs_handle_t *h)
{
    mounted(s,id);assert(owner==23&&!opened);
    unsigned type=path_type(p);assert(type);
    writable=(mode&EG_FS_OPEN_WRITE)!=0;
    if(writable){assert(status.writable&&temp&&!update&&(mode&EG_FS_OPEN_EXCLUSIVE));assert(!(type==1?bin_size:mft_size));}
    else assert(mode==EG_FS_OPEN_READ);
    opened=type;pos=0;*h=type;++opens;return ESP_OK;
}
esp_err_t eg_fs_close(eg_storage_t *s,uint8_t owner,eg_fs_handle_t h)
{
    assert(s==&storage&&owner==23&&opened==h);++closes;
    if(fault==FAIL_CLOSE){status.state=EG_VOLUME_QUARANTINED;status.cleanup_error=ESP_FAIL;return ESP_FAIL;}
    opened=0;return ESP_OK;
}
esp_err_t eg_fs_write(eg_storage_t *s,uint8_t owner,eg_fs_handle_t h,const void *p,size_t n,size_t *out)
{
    assert(s==&storage&&owner==23&&h==opened&&writable&&n);
    if(fault==FAIL_WRITE){*out=0;return ESP_FAIL;}
    if(n>61)n=61;
    size_t *size=h==1?&bin_size:&mft_size;
    uint8_t *disk=h==1?disk_image:disk_manifest;
    assert(pos+n<=(h==1?sizeof(disk_image):sizeof(disk_manifest)));
    memcpy(disk+pos,p,n);pos+=n;*size=pos;*out=n;return ESP_OK;
}
esp_err_t eg_fs_read(eg_storage_t *s,uint8_t owner,eg_fs_handle_t h,void *p,size_t n,size_t *out)
{
    assert(s==&storage&&owner==23&&h==opened&&!writable&&n);
    if(fault==FAIL_READ){*out=0;return ESP_FAIL;}
    if(n>73)n=73;
    const uint8_t *disk=h==1?disk_image:disk_manifest;size_t size=h==1?bin_size:mft_size;
    assert(pos+n<=size);memcpy(p,disk+pos,n);pos+=n;*out=n;return ESP_OK;
}
static esp_err_t admit(const uint8_t m[148]){return fault==BAD_SIG||memcmp(m,manifest,148)?ESP_ERR_INVALID_CRC:ESP_OK;}
static esp_err_t stream(void *ctx,uint32_t n,uint8_t scratch[1024],eg_fw_sd_sink_t sink,void *sink_ctx)
{
    assert(!ctx&&n==IMAGE&&scratch&&sink);++streams;
    uint32_t limit=fault==SHORT_STREAM?IMAGE-16:IMAGE;
    for(uint32_t off=0;off<limit;){
        size_t size=limit-off;if(size>1024)size=1024;
        memcpy(scratch,image+off,size);esp_err_t e=sink(sink_ctx,scratch,size);if(e)return e;off+=(uint32_t)size;
        if(fault==STREAM_FAIL)return ESP_FAIL;
    }
    return ESP_OK;
}
static esp_err_t stage(eg_fw_sd_result_t *r)
{uint8_t scratch[1024];return eg_firmware_sd_stage(&storage,23,manifest,admit,stream,NULL,scratch,r);}
static esp_err_t verify(eg_fw_sd_result_t *r)
{uint8_t scratch[1024];return eg_firmware_sd_verify(&storage,23,admit,scratch,r);}
int main(void)
{
    eg_fw_sd_result_t r;
    for(unsigned f=GOOD;f<=FAIL_MOUNT;f++){
        reset(f);esp_err_t e=stage(&r);
        if(f==GOOD){assert(!e&&r.published&&r.bytes==IMAGE&&update&&!temp&&renames==1&&opens==closes&&mounts==unmounts);
            assert(!verify(&r)&&r.published&&r.bytes==IMAGE&&mounts==unmounts);
            disk_image[100]^=1;assert(verify(&r)==ESP_ERR_INVALID_CRC&&!r.published);}
        else {
            assert(e);
            if(f==FAIL_UNMOUNT){assert(update&&r.published&&r.cleanup_error);}
            else assert(!update&&!r.published&&!renames);
            if(f==BAD_SIG)assert(!mounts&&!streams);
            if(f==FAIL_CLOSE)assert(temp&&r.cleanup_error&&!unmounts);
            else if(f!=FAIL_UNMOUNT&&f!=FAIL_MOUNT)assert(!temp&&opens==closes&&mounts==unmounts);
        }
    }
    reset(GOOD);backup=true;assert(!stage(&r)&&streams==1&&!temp&&backup&&update);
    assert(!verify(&r)&&backup);
    reset(GOOD);backup=true;auto_recovery=false;assert(stage(&r)&&!streams&&backup);auto_recovery=true;
    reset(GOOD);marker=true;assert(stage(&r)&&!streams&&!temp);
    reset(GOOD);temp=true;assert(stage(&r)&&temp&&!streams);
    reset(GOOD);update=true;assert(stage(&r)&&update&&!streams);
    reset(GOOD);other_handle=true;assert(stage(&r)&&!mounts);
    reset(GOOD);multiple=true;assert(stage(&r)&&!mounts);
    reset(GOOD);no_sd=true;assert(stage(&r)==ESP_ERR_NOT_SUPPORTED&&!mounts);
    reset(GOOD);status=(eg_volume_status_t){.state=EG_VOLUME_MOUNTED,.writable=false};
    assert(stage(&r)&&!mounts&&!unmounts&&status.state==EG_VOLUME_MOUNTED);
    reset(GOOD);status=(eg_volume_status_t){.state=EG_VOLUME_MOUNTED,.writable=true};
    assert(!stage(&r)&&!mounts&&!unmounts&&status.state==EG_VOLUME_MOUNTED);
    puts("SD stage transaction and fault paths passed");return 0;
}
