#include "eg_ota_local.h"

typedef struct {
    eg_storage_t *storage;
    const char *path;
    eg_fs_handle_t handle;
    uint8_t owner,volume;
} local_file_t;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(local_file_t)<=16,"local file state budget");
#endif

static esp_err_t volume_cleanup(const local_file_t *f)
{
    const eg_volume_status_t *v=eg_storage_status(f->storage,f->volume);
    return v&&v->state==EG_VOLUME_QUARANTINED?v->cleanup_error:ESP_OK;
}
static esp_err_t close_file(void *context)
{
    local_file_t *f=context;
    if(!f->handle)return volume_cleanup(f);
    esp_err_t e=eg_fs_close(f->storage,f->owner,f->handle);
    /* Never retry unknown close ownership or close other owners' handles. */
    f->handle=0;
    return e?e:volume_cleanup(f);
}
static esp_err_t open_file(void *context,uint32_t bytes)
{
    local_file_t *f=context;
    eg_fs_info_t info;
    esp_err_t e=eg_fs_stat(f->storage,f->volume,f->path,&info);
    if(e)return e;
    if(info.kind!=EG_FS_FILE||info.size!=bytes)return ESP_ERR_INVALID_SIZE;
    e=eg_fs_open(f->storage,f->owner,f->volume,f->path,EG_FS_OPEN_READ,&f->handle);
    if(e)return e;
    /* Check the actual opened file too, not just its path metadata. */
    uint64_t pos;
    e=eg_fs_seek(f->storage,f->owner,f->handle,0,EG_FS_SEEK_END,&pos);
    if(e)return e;
    if(pos!=bytes)return ESP_ERR_INVALID_SIZE;
    e=eg_fs_seek(f->storage,f->owner,f->handle,0,EG_FS_SEEK_SET,&pos);
    return e?e:(pos?ESP_ERR_INVALID_STATE:ESP_OK);
}
static esp_err_t read_file(void *context,void *buffer,size_t capacity,size_t *got)
{
    local_file_t *f=context;
    return eg_fs_read(f->storage,f->owner,f->handle,buffer,capacity,got);
}
esp_err_t eg_ota_local_install(eg_ota_t *ota,eg_storage_t *storage,uint8_t owner,
    uint8_t volume,const char *manifest_path,const char *image_path,
    void *scratch,size_t capacity,eg_ota_stream_result_t *r)
{
    if(!r)return ESP_ERR_INVALID_ARG;
    *r=(eg_ota_stream_result_t){0};
    if(!ota||!storage||owner==EG_STORAGE_NO_OWNER||volume==EG_STORAGE_NO_VOLUME||
       !eg_fs_path_valid(manifest_path,false)||!eg_fs_path_valid(image_path,false)||
       !scratch||capacity<EG_OTA_STREAM_BUFFER_BYTES)return r->error=ESP_ERR_INVALID_ARG;
    eg_ota_progress_t progress;eg_ota_status_t status;
    const eg_volume_status_t *v=eg_storage_status(storage,volume);
    if(!v)return r->error=ESP_ERR_NOT_FOUND;
    if(v->state==EG_VOLUME_QUARANTINED){
        r->cleanup_error=v->cleanup_error;return r->error=ESP_ERR_INVALID_STATE;
    }
    if(v->state!=EG_VOLUME_MOUNTED||!storage->running||storage->busy||
       (storage->events&&storage->events->dispatching)||eg_fs_owner_has_handles(storage,owner)||
       !eg_ota_status(ota,&status)||status.running_slot!=status.boot_slot||
       !eg_ota_progress(ota,&progress)||progress.state==EG_OTA_WRITING||
       progress.state==EG_OTA_QUARANTINED)return r->error=ESP_ERR_INVALID_STATE;

    uint8_t manifest[EG_OTA_MANIFEST_BYTES];
    local_file_t f={.storage=storage,.path=manifest_path,.owner=owner,.volume=volume};
    esp_err_t e=open_file(&f,sizeof(manifest));
    size_t offset=0;
    while(!e&&offset<sizeof(manifest)){
        size_t n=0;
        e=read_file(&f,manifest+offset,sizeof(manifest)-offset,&n);
        if(!e){
            if(!n||n>sizeof(manifest)-offset)e=ESP_ERR_INVALID_SIZE;
            else offset+=n;
        }
    }
    if(!e){
        uint8_t extra;size_t n=0;
        e=read_file(&f,&extra,1,&n);
        if(!e&&n)e=ESP_ERR_INVALID_SIZE;
    }
    r->cleanup_error=close_file(&f);
    if(e||r->cleanup_error)return r->error=e?e:r->cleanup_error;
    f.path=image_path;
    const eg_ota_stream_source_t source={open_file,read_file,close_file,&f};
    return eg_ota_stream_install(ota,manifest,sizeof(manifest),&source,scratch,capacity,r);
}
