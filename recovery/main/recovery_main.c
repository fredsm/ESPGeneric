#include "sdkconfig.h"
#include "single_layout.h"
#include "recovery_policy.h"
#include "recovery_identity.h"
#include "eg_ota_crypto.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "esp_app_desc.h"
#include "esp_image_format.h"
#include "esp_system.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "mbedtls/sha256.h"
#include <stdio.h>
#include <string.h>
#ifdef EG_REC_NET_LAYOUT
#include "recovery_request.h"
#include "recovery_https.h"
#include "recovery_link.h"
#include "recovery_ca.h"
/* Keep the complete native HTTPS path linked in unprovisioned size builds.
 * An empty anchor still fails closed at runtime. */
static const volatile size_t recovery_ca_size=sizeof(recovery_ca);
#endif
#ifdef EG_REC_SD
#include "recovery_sd.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static bool factory_selected(const esp_partition_t *factory)
{
    return eg_single_is(esp_ota_get_running_partition(),factory)&&
           eg_single_is(esp_ota_get_boot_partition(),factory);
}
static bool receive(void *data,size_t len)
{
    uint8_t *p=data;
    while(len){
        int n=uart_read_bytes(UART_NUM_0,p,len,pdMS_TO_TICKS(10000));
        if(n<=0)return false;
        p+=n;len-=(size_t)n;
    }
    return true;
}
static void reply(const char *s){puts(s);fflush(stdout);}
static esp_err_t authenticated(const uint8_t *m,eg_rec_info_t *info)
{
    if(!eg_rec_parse(m,EG_REC_MANIFEST_BYTES,eg_recovery_compatibility,info))return ESP_ERR_INVALID_VERSION;
    return eg_ota_verify_signature(m,EG_REC_SIGNED_BYTES,m+EG_REC_SIGNED_BYTES);
}
static esp_err_t load_checkpoint(nvs_handle_t nvs,eg_rec_checkpoint_t *state,size_t *len)
{
    memset(state,0,sizeof(*state));*len=sizeof(*state);
    esp_err_t e=nvs_get_blob(nvs,"checkpoint",state,len);
    if(e==ESP_ERR_NVS_NOT_FOUND){*len=0;return ESP_OK;}
    if(e)return ESP_ERR_INVALID_STATE;
    eg_rec_info_t high,prior;
    if((*len!=EG_REC_MANIFEST_BYTES&&*len!=sizeof(*state))||authenticated(state->current,&high)||
       !eg_rec_admit(state->current,&high,eg_recovery_minimum,NULL))return ESP_ERR_INVALID_STATE;
    if(*len==sizeof(*state)&&(authenticated(state->previous,&prior)||
       !eg_rec_restore_admit(state->previous,&prior,eg_recovery_minimum,state,*len)))return ESP_ERR_INVALID_STATE;
    return ESP_OK;
}
static esp_err_t save_checkpoint(nvs_handle_t nvs,const uint8_t *manifest,const uint8_t *previous)
{
    eg_rec_checkpoint_t state;
    memcpy(state.current,manifest,EG_REC_MANIFEST_BYTES);
    if(previous)memcpy(state.previous,previous,EG_REC_MANIFEST_BYTES);
    esp_err_t e=nvs_set_blob(nvs,"checkpoint",&state,previous?sizeof(state):EG_REC_MANIFEST_BYTES);
    return (e||nvs_commit(nvs))?ESP_ERR_INVALID_STATE:ESP_OK;
}
static bool header_valid(const uint8_t *scratch)
{
    esp_image_header_t h;memcpy(&h,scratch,sizeof(h));
#if CONFIG_IDF_TARGET_ESP32S3
    const esp_chip_id_t chip=ESP_CHIP_ID_ESP32S3;
#else
    const esp_chip_id_t chip=ESP_CHIP_ID_ESP32P4;
#endif
    return h.magic==ESP_IMAGE_HEADER_MAGIC&&h.segment_count&&h.segment_count<=ESP_IMAGE_MAX_SEGMENTS&&
           h.hash_appended==1&&h.chip_id==chip;
}
typedef esp_err_t (*read_chunk_t)(void *,void *,size_t);
static esp_err_t uart_chunk(void *ctx,void *data,size_t n)
{
    (void)ctx;reply("EG chunk");return receive(data,n)?ESP_OK:ESP_ERR_TIMEOUT;
}
/* The input transport has no access to boot selection or flash handles. */
static esp_err_t write_image(const esp_partition_t *factory,const esp_partition_t *app,
    const uint8_t *manifest,const eg_rec_info_t *parsed,read_chunk_t reader,void *ctx,
    uint8_t scratch[EG_REC_CHUNK])
{
    eg_rec_info_t info=*parsed;
    esp_err_t e=ESP_OK;
    if(!factory_selected(factory))return ESP_ERR_INVALID_STATE;
    uint8_t digest[32];
    esp_ota_handle_t handle=0;
    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    if(mbedtls_sha256_starts(&hash,0)){mbedtls_sha256_free(&hash);return ESP_FAIL;}
    uint32_t offset=0;
    while(offset<info.bytes){
        size_t n=info.bytes-offset;
        if(n>EG_REC_CHUNK)n=EG_REC_CHUNK;
        e=reader(ctx,scratch,n);if(e)goto done;
        if(!factory_selected(factory)){e=ESP_ERR_INVALID_STATE;goto done;}
        if(!offset){
            if(!header_valid(scratch)){e=ESP_ERR_OTA_VALIDATE_FAILED;goto done;}
            e=esp_ota_begin(app,OTA_WITH_SEQUENTIAL_WRITES,&handle);
            if(e||!handle){if(!e)e=ESP_ERR_INVALID_STATE;goto done;}
        }
        e=esp_ota_write(handle,scratch,n);if(e)goto done;
        if(mbedtls_sha256_update(&hash,scratch,n)){e=ESP_FAIL;goto done;}
        offset+=(uint32_t)n;
    }
    if(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,manifest+52,32)){e=ESP_ERR_INVALID_CRC;goto done;}
    e=esp_ota_end(handle);handle=0;if(e)goto done;
    esp_partition_pos_t pos={.offset=app->address,.size=info.bytes};
    esp_image_metadata_t metadata;
    e=esp_image_get_metadata(&pos,&metadata);if(e)goto done;
    if(metadata.image_len!=info.bytes){e=ESP_ERR_INVALID_SIZE;goto done;}
    esp_app_desc_t desc;uint16_t version[3];
    e=esp_ota_get_partition_description(app,&desc);if(e)goto done;
    if(!eg_rec_version(desc.version,sizeof(desc.version),version)||memcmp(version,info.version,sizeof(version))){
        e=ESP_ERR_INVALID_VERSION;goto done;
    }
    /* Verify actual flash before selecting the application. */
    if(mbedtls_sha256_starts(&hash,0)){e=ESP_FAIL;goto done;}
    for(offset=0;offset<info.bytes;){
        size_t n=info.bytes-offset;if(n>EG_REC_CHUNK)n=EG_REC_CHUNK;
        e=esp_partition_read(app,offset,scratch,n);if(e)goto done;
        if(mbedtls_sha256_update(&hash,scratch,n)){e=ESP_FAIL;goto done;}
        offset+=(uint32_t)n;
    }
    if(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,manifest+52,32)){e=ESP_ERR_INVALID_CRC;goto done;}
    if(!factory_selected(factory)){e=ESP_ERR_INVALID_STATE;goto done;}
done:
    mbedtls_sha256_free(&hash);
    if(handle){esp_err_t abort=esp_ota_abort(handle);if(abort&&abort!=ESP_ERR_NOT_FOUND)return ESP_ERR_INVALID_STATE;}
    return e;
}
#ifdef EG_REC_SD
static esp_err_t sd_trial_set(nvs_handle_t,const uint8_t *);
#endif
static esp_err_t uart_install(const esp_partition_t *factory,const esp_partition_t *app,nvs_handle_t nvs)
{
    uint8_t manifest[EG_REC_MANIFEST_BYTES];
    eg_rec_checkpoint_t state;size_t len;
    eg_rec_info_t info;
    if(!factory_selected(factory))return ESP_ERR_INVALID_STATE;
    reply("EG manifest");
    if(!receive(manifest,sizeof(manifest)))return ESP_ERR_TIMEOUT;
    esp_err_t e=authenticated(manifest,&info);if(e)return e;
    e=load_checkpoint(nvs,&state,&len);if(e)return e;
    if(!eg_rec_admit(manifest,&info,eg_recovery_minimum,len?state.current:NULL))return ESP_ERR_INVALID_VERSION;
#ifdef EG_REC_SD
    e=sd_trial_set(nvs,NULL);if(e)return e;
#endif
    /* UART advances the floor, but cannot grant a new backup authorization.
     * Same-release retry retains the existing exact backup authorization. */
    if(!len||!eg_rec_exact(manifest,state.current)){
        e=save_checkpoint(nvs,manifest,NULL);if(e)return e;
    }
    uint8_t scratch[EG_REC_CHUNK];
    return write_image(factory,app,manifest,&info,uart_chunk,NULL,scratch);
}
#ifdef EG_REC_SD
#define UPDATE_BIN EG_REC_SD_UPDATE "/firmware.bin"
#define UPDATE_MFT EG_REC_SD_UPDATE "/firmware.mft"
#define BACKUP_BIN EG_REC_SD_BACKUP "/firmware.bin"
#define BACKUP_MFT EG_REC_SD_BACKUP "/firmware.mft"
typedef struct {const char *dir,*bin,*mft;} backup_paths_t;
static const backup_paths_t backups[]={
    {EG_REC_SD_BACKUP,BACKUP_BIN,BACKUP_MFT},
    {EG_REC_SD_BACKUP2,EG_REC_SD_BACKUP2 "/firmware.bin",EG_REC_SD_BACKUP2 "/firmware.mft"}
};
/* Only recovery writes this marker. It pins an unfinished installation to the
 * authenticated high-water manifest; the previous manifest is in checkpoint. */
static esp_err_t sd_trial_set(nvs_handle_t nvs,const uint8_t *manifest)
{
#ifdef EG_REC_SD_AUTO
    esp_err_t e=manifest?nvs_set_blob(nvs,EG_REC_SD_TRIAL_KEY,manifest+52,32):nvs_erase_key(nvs,EG_REC_SD_TRIAL_KEY);
    if(!manifest&&e==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    return (e||nvs_commit(nvs))?ESP_ERR_INVALID_STATE:ESP_OK;
#else
    (void)nvs;(void)manifest;return ESP_OK;
#endif
}
static esp_err_t sd_trial_pending(nvs_handle_t nvs,const eg_rec_checkpoint_t *state,size_t len,bool *pending)
{
    *pending=false;
#ifdef EG_REC_SD_AUTO
    uint8_t hash[32];size_t n=sizeof(hash);
    esp_err_t e=nvs_get_blob(nvs,EG_REC_SD_TRIAL_KEY,hash,&n);
    if(e==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(e)return e==ESP_ERR_NVS_INVALID_LENGTH?ESP_ERR_INVALID_VERSION:ESP_ERR_INVALID_STATE;
    if(n!=sizeof(hash)||len!=sizeof(*state)||memcmp(hash,state->current+52,sizeof(hash)))return ESP_ERR_INVALID_VERSION;
    *pending=true;return ESP_OK;
#else
    (void)nvs;(void)state;(void)len;return ESP_OK;
#endif
}
static esp_err_t fd_read(void *ctx,void *data,size_t n)
{
    int fd=*(int *)ctx;uint8_t *p=data;
    while(n){ssize_t got=read(fd,p,n);if(got<=0)return ESP_ERR_INVALID_SIZE;p+=got;n-=(size_t)got;}
    return ESP_OK;
}
static esp_err_t fd_write(int fd,const void *data,size_t n)
{
    const uint8_t *p=data;
    while(n){ssize_t put=write(fd,p,n);if(put<=0)return ESP_FAIL;p+=put;n-=(size_t)put;}
    return ESP_OK;
}
static bool exact_size(int fd,uint32_t bytes)
{
    struct stat st;return fstat(fd,&st)==0&&S_ISREG(st.st_mode)&&st.st_size==(off_t)bytes;
}
static esp_err_t close_checked(int fd,esp_err_t e)
{
    return close(fd)==0?e:ESP_ERR_INVALID_STATE;
}
static esp_err_t card_manifest(const char *path,uint8_t *m,eg_rec_info_t *info)
{
    int fd=open(path,O_RDONLY);if(fd<0)return ESP_ERR_NOT_FOUND;
    esp_err_t e=exact_size(fd,EG_REC_MANIFEST_BYTES)?fd_read(&fd,m,EG_REC_MANIFEST_BYTES):ESP_ERR_INVALID_SIZE;
    e=close_checked(fd,e);return e?e:authenticated(m,info);
}
/* Full pre-erase media pass; same open descriptor is then rewound for install.
 * Hash again while writing, and verify the resulting flash before boot. */
static esp_err_t card_verify(int fd,const uint8_t *m,const eg_rec_info_t *info,uint8_t scratch[EG_REC_CHUNK])
{
    if(!exact_size(fd,info->bytes)||lseek(fd,0,SEEK_SET)!=0)return ESP_ERR_INVALID_SIZE;
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    esp_err_t e=mbedtls_sha256_starts(&hash,0)?ESP_FAIL:ESP_OK;
    uint8_t digest[32];
    for(uint32_t off=0;!e&&off<info->bytes;){
        size_t n=info->bytes-off;if(n>EG_REC_CHUNK)n=EG_REC_CHUNK;
        e=fd_read(&fd,scratch,n);if(e)break;
        if(!off){
            uint16_t version[3];uint32_t magic;memcpy(&magic,scratch+32,4);
            if(!header_valid(scratch)||magic!=ESP_APP_DESC_MAGIC_WORD||
               !eg_rec_version((const char *)scratch+48,32,version)||memcmp(version,info->version,sizeof(version)))
                {e=ESP_ERR_OTA_VALIDATE_FAILED;break;}
        }
        if(mbedtls_sha256_update(&hash,scratch,n))e=ESP_FAIL;
        off+=(uint32_t)n;
    }
    if(!e&&(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,m+52,32)))e=ESP_ERR_INVALID_CRC;
    mbedtls_sha256_free(&hash);
    if(!e&&(!exact_size(fd,info->bytes)||lseek(fd,0,SEEK_SET)!=0))e=ESP_ERR_INVALID_SIZE;
    return e;
}
static esp_err_t flash_verify(const esp_partition_t *app,const uint8_t *m,const eg_rec_info_t *info,
                              uint8_t scratch[EG_REC_CHUNK])
{
    uint8_t digest[32];mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    esp_err_t e=mbedtls_sha256_starts(&hash,0)?ESP_FAIL:ESP_OK;
    for(uint32_t off=0;!e&&off<info->bytes;){
        size_t n=info->bytes-off;if(n>EG_REC_CHUNK)n=EG_REC_CHUNK;
        e=esp_partition_read(app,off,scratch,n);if(e)break;
        if(mbedtls_sha256_update(&hash,scratch,n))e=ESP_FAIL;
        off+=(uint32_t)n;
    }
    if(!e&&(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,m+52,32)))e=ESP_ERR_INVALID_CRC;
    mbedtls_sha256_free(&hash);return e;
}
static esp_err_t verify_backup(const backup_paths_t *slot,const uint8_t *m,const eg_rec_info_t *info,uint8_t scratch[EG_REC_CHUNK])
{
    uint8_t disk[EG_REC_MANIFEST_BYTES];eg_rec_info_t parsed;
    esp_err_t e=card_manifest(slot->mft,disk,&parsed);
    if(e)return e;
    if(!eg_rec_exact(m,disk))return ESP_ERR_INVALID_VERSION;
    int fd=open(slot->bin,O_RDONLY);if(fd<0)return ESP_ERR_NOT_FOUND;
    return close_checked(fd,card_verify(fd,m,info,scratch));
}
static esp_err_t backup_flash(const backup_paths_t *slot,const esp_partition_t *app,const uint8_t *m,const eg_rec_info_t *info,
                              uint8_t scratch[EG_REC_CHUNK])
{
    /* Create exclusively; the caller selects a safe unprotected slot. */
    if(mkdir(slot->dir,0700)!=0){
        if(errno==EEXIST)return verify_backup(slot,m,info,scratch);
        return ESP_FAIL;
    }
    int fd=open(slot->bin,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return ESP_FAIL;
    esp_err_t e=ESP_OK;
    for(uint32_t off=0;!e&&off<info->bytes;){
        size_t n=info->bytes-off;if(n>EG_REC_CHUNK)n=EG_REC_CHUNK;
        e=esp_partition_read(app,off,scratch,n);if(!e)e=fd_write(fd,scratch,n);
        off+=(uint32_t)n;
    }
    if(!e&&fsync(fd))e=ESP_FAIL;
    e=close_checked(fd,e);if(e)return e;
    fd=open(slot->bin,O_RDONLY);if(fd<0)return ESP_FAIL;
    e=close_checked(fd,card_verify(fd,m,info,scratch));if(e)return e;
    /* The authenticated manifest is the last, flushed commit marker. */
    fd=open(slot->mft,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return ESP_FAIL;
    e=fd_write(fd,m,EG_REC_MANIFEST_BYTES);if(!e&&fsync(fd))e=ESP_FAIL;
    e=close_checked(fd,e);if(e)return e;
    return verify_backup(slot,m,info,scratch);
}
/* Locate the exact authorized backup, never choose by directory age. */
static esp_err_t find_backup(const uint8_t *m,const eg_rec_info_t *info,uint8_t *scratch,const backup_paths_t **out)
{
    esp_err_t last=ESP_ERR_NOT_FOUND;*out=NULL;
    for(unsigned i=0;i<2;i++){
        esp_err_t e=verify_backup(&backups[i],m,info,scratch);
        if(!e){*out=&backups[i];return ESP_OK;}
        if(e==ESP_ERR_INVALID_STATE)return e;
        if(e!=ESP_ERR_NOT_FOUND)last=e;
    }
    return last;
}
static esp_err_t rotate_backup(const esp_partition_t *app,const uint8_t *m,const eg_rec_info_t *info,
    const uint8_t *protected_manifest,uint8_t *scratch)
{
#ifndef EG_REC_SD_AUTO
    (void)protected_manifest;return backup_flash(&backups[0],app,m,info,scratch);
#else
    const backup_paths_t *found;
    esp_err_t e=find_backup(m,info,scratch,&found);
    if(!e)return ESP_OK;
    if(e==ESP_ERR_INVALID_STATE)return e;
    /* Prefer an empty slot. Never delete an incomplete or unknown directory. */
    for(unsigned i=0;i<2;i++){
        struct stat st;
        if(stat(backups[i].dir,&st)!=0&&errno==ENOENT)return backup_flash(&backups[i],app,m,info,scratch);
    }
    for(unsigned i=0;i<2;i++){
        const backup_paths_t *slot=&backups[i];
        uint8_t disk[EG_REC_MANIFEST_BYTES];eg_rec_info_t parsed;
        e=card_manifest(slot->mft,disk,&parsed);
        if(e==ESP_ERR_INVALID_STATE)return e;
        if(e|| (protected_manifest&&eg_rec_exact(disk,protected_manifest)))continue;
        /* Reclaim only a fully authenticated, verified obsolete pair. */
        if(!eg_rec_admit(m,info,eg_recovery_minimum,disk)||eg_rec_exact(m,disk))continue;
        e=verify_backup(slot,disk,&parsed,scratch);
        if(e==ESP_ERR_INVALID_STATE)return e;
        if(e)continue;
        if(unlink(slot->mft)||unlink(slot->bin)||rmdir(slot->dir))return ESP_FAIL;
        return backup_flash(slot,app,m,info,scratch);
    }
    return ESP_ERR_INVALID_STATE;
#endif
}
#ifdef EG_REC_SD_AUTO
/* Retire only a verified, checkpoint-bound updater-owned pair. A failed
 * cleanup never invalidates a verified install or authorizes a new erase. */
static void retire_update(const uint8_t *m,uint8_t *scratch)
{
    uint8_t disk[EG_REC_MANIFEST_BYTES];eg_rec_info_t info;
    if(card_manifest(UPDATE_MFT,disk,&info)||!eg_rec_exact(m,disk))return;
    int fd=open(UPDATE_BIN,O_RDONLY);if(fd<0)return;
    if(close_checked(fd,card_verify(fd,disk,&info,scratch)))return;
    if(unlink(UPDATE_MFT)||unlink(UPDATE_BIN)||rmdir(EG_REC_SD_UPDATE))reply("EG SD stage cleanup required");
}
#endif
static esp_err_t request(const char *path,bool *present)
{
    struct stat st;
    *present=false;
    if(stat(path,&st)!=0)return errno==ENOENT?ESP_OK:ESP_FAIL;
    if(!S_ISREG(st.st_mode)||st.st_size!=0)return ESP_ERR_INVALID_ARG;
    *present=true;return ESP_OK;
}
static esp_err_t sd_install(const esp_partition_t *factory,const esp_partition_t *app,nvs_handle_t nvs)
{
    bool restore,retry,pending;
    esp_err_t e=request(EG_REC_SD_RESTORE_REQ,&restore);if(e)return e;
    e=request(EG_REC_SD_UPDATE_REQ,&retry);if(e)return e;
    if(restore&&retry)return ESP_ERR_INVALID_ARG;
    eg_rec_checkpoint_t state;size_t len;
    e=load_checkpoint(nvs,&state,&len);if(e)return e;
    e=sd_trial_pending(nvs,&state,len,&pending);if(e)return e;
    bool automatic= pending&&!restore&&!retry;
    if(automatic)restore=true;
    uint8_t m[EG_REC_MANIFEST_BYTES],scratch[EG_REC_CHUNK];eg_rec_info_t info;
    const backup_paths_t *slot=NULL;
    if(restore){
        if(len!=sizeof(state))return ESP_ERR_INVALID_VERSION;
        memcpy(m,state.previous,sizeof(m));e=authenticated(m,&info);if(e)return e;
        if(!eg_rec_restore_admit(m,&info,eg_recovery_minimum,&state,len))return ESP_ERR_INVALID_VERSION;
        e=find_backup(m,&info,scratch,&slot);if(e)return e;
    }else{
        e=card_manifest(UPDATE_MFT,m,&info);if(e)return e;
    }
#ifdef EG_REC_SD_AUTO
    /* No authenticated baseline means no safe backup. Only blank/unbootable
     * initial provisioning can proceed; a plausible existing native app
     * requires a provisioned signed checkpoint rather than silent overwrite. */
    if(!len){
        e=esp_partition_read(app,0,scratch,EG_REC_CHUNK);if(e)return e;
        if(header_valid(scratch))return ESP_ERR_INVALID_STATE;
    }
#endif
    bool same=len&&eg_rec_exact(m,state.current);
    if(!restore&&(!eg_rec_admit(m,&info,eg_recovery_minimum,len?state.current:NULL)||(same&&!retry)))
        return ESP_ERR_INVALID_VERSION;
    int fd=open(restore?slot->bin:UPDATE_BIN,O_RDONLY);if(fd<0)return ESP_ERR_NOT_FOUND;
    e=card_verify(fd,m,&info,scratch);if(e)goto done;
    const uint8_t *previous=NULL;
    if(!restore&&!same&&len){
        eg_rec_info_t prior;previous=state.current;
        e=authenticated(previous,&prior);if(e)goto done;
        e=flash_verify(app,previous,&prior,scratch);
        if(e==ESP_ERR_INVALID_CRC&&len==sizeof(state)){
            previous=state.previous;e=authenticated(previous,&prior);
            if(!e)e=flash_verify(app,previous,&prior,scratch);
        }
        if(e)goto done;
        e=rotate_backup(app,previous,&prior,len==sizeof(state)?state.previous:NULL,scratch);if(e)goto done;
    }else if(!restore&&same&&len==sizeof(state)){
        eg_rec_info_t prior;e=authenticated(state.previous,&prior);
        if(!e)e=find_backup(state.previous,&prior,scratch,&slot);
        if(e)goto done;
        previous=state.previous;
    }
    if(((restore&&!automatic)||retry)&&unlink(restore?EG_REC_SD_RESTORE_REQ:EG_REC_SD_UPDATE_REQ)!=0){e=ESP_FAIL;goto done;}
    if(!factory_selected(factory)){e=ESP_ERR_INVALID_STATE;goto done;}
    if(!restore&&!same){
        /* The old marker must never refer to a new checkpoint. */
        if(pending){e=sd_trial_set(nvs,NULL);if(e)goto done;}
        e=save_checkpoint(nvs,m,previous);if(e)goto done;
    }
    if(!restore&&previous){e=sd_trial_set(nvs,m);if(e)goto done;}
    e=write_image(factory,app,m,&info,fd_read,&fd,scratch);
    if(!e&&!exact_size(fd,info.bytes))e=ESP_ERR_INVALID_SIZE;
done:
    e=close_checked(fd,e);
#ifdef EG_REC_SD_AUTO
    if(!e){
        if(restore){e=sd_trial_set(nvs,NULL);if(!e)retire_update(state.current,scratch);}
        else retire_update(m,scratch);
    }
#endif
    return e;
}

#endif
#ifdef EG_REC_NET_LAYOUT
static esp_err_t network_clear(nvs_handle_t nvs)
{
    esp_err_t e=nvs_erase_key(nvs,EG_REC_REQ_KEY);
    if(e==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    return e?e:nvs_commit(nvs);
}
static bool candidate_header(const uint8_t *p,const eg_rec_info_t *info)
{
    uint32_t magic;uint16_t version[3];memcpy(&magic,p+32,4);
    return header_valid(p)&&magic==ESP_APP_DESC_MAGIC_WORD&&eg_rec_version((const char *)p+48,32,version)&&
        !memcmp(version,info->version,sizeof(version));
}
/* Authenticate the complete image over the first HTTPS pass without touching
 * application flash. The same authenticated digest is enforced a second time
 * by write_image, including native and physical flash verification. */
static esp_err_t network_preflight(eg_rec_http_t *http,const eg_rec_request_t *req,const eg_rec_info_t *info,uint8_t *scratch)
{
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    esp_err_t e=mbedtls_sha256_starts(&hash,0)?ESP_FAIL:ESP_OK;uint8_t digest[32];
    for(uint32_t off=0;!e&&off<info->bytes;){
        size_t n=info->bytes-off;if(n>EG_REC_CHUNK)n=EG_REC_CHUNK;
        e=eg_rec_http_read(http,scratch,n);if(e)break;
        if(!off&&!candidate_header(scratch,info)){e=ESP_ERR_OTA_VALIDATE_FAILED;break;}
        if(mbedtls_sha256_update(&hash,scratch,n)){e=ESP_FAIL;break;}off+=(uint32_t)n;
    }
    if(!e&&(mbedtls_sha256_finish(&hash,digest)||memcmp(digest,req->manifest+52,32)))e=ESP_ERR_INVALID_CRC;
    mbedtls_sha256_free(&hash);
    if(!e)e=eg_rec_http_complete(http);
    return e;
}
typedef struct {eg_rec_http_t *http;const eg_rec_info_t *info;bool first;} network_reader_t;
static esp_err_t network_read(void *ctx,void *data,size_t n)
{
    network_reader_t *reader=ctx;
    esp_err_t e=eg_rec_http_read(reader->http,data,n);
    if(!e&&reader->first){reader->first=false;if(!candidate_header(data,reader->info))return ESP_ERR_OTA_VALIDATE_FAILED;}
    return e;
}
static esp_err_t network_install(const esp_partition_t *factory,const esp_partition_t *app,nvs_handle_t nvs)
{
    eg_rec_request_t req;size_t n=sizeof(req);
    esp_err_t e=nvs_get_blob(nvs,EG_REC_REQ_KEY,&req,&n);
    if(e==ESP_ERR_NVS_NOT_FOUND)return ESP_ERR_NOT_FOUND;
    if(e||n!=sizeof(req)||!eg_rec_request_valid(&req)||recovery_ca_size<=1)return ESP_ERR_INVALID_VERSION;
    eg_rec_info_t info;e=authenticated(req.manifest,&info);if(e)return e;
    eg_rec_checkpoint_t state;size_t len;e=load_checkpoint(nvs,&state,&len);if(e)return e;
    if(!eg_rec_admit(req.manifest,&info,eg_recovery_minimum,len?state.current:NULL))return ESP_ERR_INVALID_VERSION;
    char url[EG_REC_URL_MAX+20];size_t base=strlen(req.base);
    int count=snprintf(url,sizeof(url),"%s%sfirmware.bin",req.base,req.base[base-1]=='/'?"":"/");
    if(count<0||(size_t)count>=sizeof(url))return ESP_ERR_INVALID_SIZE;
    eg_rec_wifi_t wifi={0};
#ifdef EG_REC_NET_WIFI
    n=sizeof(wifi);e=nvs_get_blob(nvs,EG_REC_WIFI_KEY,&wifi,&n);
    if(e||n!=sizeof(wifi)||!eg_rec_wifi_valid(&wifi)){eg_rec_wipe(&wifi,sizeof(wifi));return ESP_ERR_INVALID_ARG;}
#endif
    esp_netif_t *iface=NULL;e=eg_rec_link_start(&wifi,&iface);eg_rec_wipe(&wifi,sizeof(wifi));
    eg_rec_http_t http={0};uint8_t scratch[EG_REC_CHUNK];
    if(!e)e=eg_rec_http_open(&http,iface,url,(const char *)recovery_ca,sizeof(recovery_ca),info.bytes);
    if(!e)e=network_preflight(&http,&req,&info,scratch);
    esp_err_t cleanup=eg_rec_http_close(&http);if(cleanup)e=ESP_ERR_INVALID_STATE;
    if(!e&&!factory_selected(factory))e=ESP_ERR_INVALID_STATE;
    /* Request remains pinned through interruption. An exact high-water
     * request may retry, but never authorize an older or different image. */
    if(!e&&(!len||!eg_rec_exact(req.manifest,state.current)))e=save_checkpoint(nvs,req.manifest,NULL);
    if(!e)e=eg_rec_http_open(&http,iface,url,(const char *)recovery_ca,sizeof(recovery_ca),info.bytes);
    network_reader_t reader={.http=&http,.info=&info,.first=true};
    if(!e)e=write_image(factory,app,req.manifest,&info,network_read,&reader,scratch);
    if(!e)e=eg_rec_http_complete(&http);
    cleanup=eg_rec_http_close(&http);if(cleanup)e=ESP_ERR_INVALID_STATE;
    cleanup=eg_rec_link_stop();if(cleanup)e=ESP_ERR_INVALID_STATE;
    /* Consume before trial selection: a rejected/aborted trial cannot loop. */
    if(!e)e=network_clear(nvs);
    return e;
}
#endif
void app_main(void)
{
    const esp_partition_t *factory,*app;
    if(!eg_single_layout(&factory,&app)||!factory_selected(factory)){
        reply("EG invalid recovery layout");return;
    }
    if(nvs_flash_init_partition("eg_config")){reply("EG checkpoint unavailable");return;}
    nvs_handle_t nvs;
    if(nvs_open_from_partition("eg_config","eg_rec",NVS_READWRITE,&nvs)){reply("EG checkpoint unavailable");return;}
#ifdef EG_REC_SD
    esp_err_t sd=eg_rec_sd_mount();
    if(!sd){
        sd=sd_install(factory,app,nvs);
        if(eg_rec_sd_unmount())sd=ESP_ERR_INVALID_STATE;
        if(!sd)sd=factory_selected(factory)?esp_ota_set_boot_partition(app):ESP_ERR_INVALID_STATE;
        if(!sd){reply("EG SD installed");nvs_close(nvs);esp_restart();return;}
        printf("EG SD failed %ld\n",(long)sd);fflush(stdout);
    }
    if(sd==ESP_ERR_INVALID_STATE||!factory_selected(factory)){nvs_close(nvs);return;}
#endif
#ifdef EG_REC_NET_LAYOUT
    esp_err_t net=network_install(factory,app,nvs);
    if(!net)net=factory_selected(factory)?esp_ota_set_boot_partition(app):ESP_ERR_INVALID_STATE;
    if(!net){reply("EG HTTPS installed");nvs_close(nvs);esp_restart();return;}
    if(net!=ESP_ERR_NOT_FOUND)printf("EG HTTPS failed %ld\n",(long)net);
    if(net==ESP_ERR_INVALID_STATE||!factory_selected(factory)){nvs_close(nvs);return;}
#endif
    /* Physical UART0 maintenance remains available without SD. */
    if(uart_driver_install(UART_NUM_0,2048,0,0,NULL,0)){
        nvs_close(nvs);reply("EG console unavailable");return;
    }
    for(;;){
        reply("EG ready");
        uint8_t magic[4];
        if(!receive(magic,sizeof(magic))||memcmp(magic,"EGUP",4)){
            (void)uart_flush_input(UART_NUM_0);continue;
        }
        esp_err_t e=uart_install(factory,app,nvs);
#ifdef EG_REC_NET_LAYOUT
        if(!e)e=network_clear(nvs);
#endif
        if(!e)e=factory_selected(factory)?esp_ota_set_boot_partition(app):ESP_ERR_INVALID_STATE;
        if(!e){
            reply("EG installed");nvs_close(nvs);
            (void)uart_wait_tx_done(UART_NUM_0,pdMS_TO_TICKS(1000));
            esp_restart();
            return;
        }
        printf("EG failed %ld\n",(long)e);fflush(stdout);
        /* Refuse uncertain cleanup or boot metadata; remain in recovery until reset. */
        if(e==ESP_ERR_INVALID_STATE||!factory_selected(factory))break;
        (void)uart_flush_input(UART_NUM_0);
    }
    nvs_close(nvs);
    (void)uart_driver_delete(UART_NUM_0);
}
