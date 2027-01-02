/* Single bounded transfer. No arbitrary paths, no raw volume access. */
#include "eg_fs.h"
#ifndef EG_STUDIO_HOST
#include "mbedtls/sha256.h"
#endif
#define ST_OWNER 213
#define ST_STAGE "Panel/.upload"
static struct {
    eg_fs_handle_t handle;
    uint8_t volume,index;
    bool staged,verifying,listing;
    uint32_t generation,revision,total,pos,deadline;
    char name[32];
    mbedtls_sha256_context sha;
} transfer19;
static esp_err_t studio_ask(unsigned,const uint8_t *,const char *);
static void studio_cleanup(void)
{
    if(transfer19.handle)(void)eg_fs_close(&storage,ST_OWNER,transfer19.handle);
    if(transfer19.staged && transfer19.generation==inspector.watch.generation[transfer19.index])
        (void)eg_fs_remove(&storage,transfer19.volume,ST_STAGE);
    if(transfer19.verifying)mbedtls_sha256_free(&transfer19.sha);
    memset(&transfer19,0,sizeof transfer19);
}
static bool studio_name(const uint8_t *name,char *out)
{
    size_t i=0;
    for(;i<20 && name[i];i++){
        unsigned c=name[i];
        if(!((c>='0' && c<='9') || (c>='a' && c<='z') || (c>='A' && c<='Z') ||
            c=='-' || c=='_' || (i && c=='.' && name[i-1]!='.')))return false;
    }
    if(!i || i==20 || name[i-1]=='.')return false;
    memcpy(out,"Panel/",6);memcpy(out+6,name,i+1);
    return true;
}
static bool studio_volume(unsigned index,eg_storage_volume_info_t *v)
{
    return index<EG_STORAGE_VOLUME_LIMIT && eg_storage_watch==&inspector.watch &&
        !eg_storage_volume_info(&storage,index,v) && v->status.state==EG_VOLUME_MOUNTED;
}
static esp_err_t studio_remove(const uint8_t *d)
{
    eg_storage_volume_info_t v;
    char name[32];
    if(!studio_volume(d[0],&v) || !studio_name(d+1,name) ||
       studio_get(d+21)!=inspector.watch.generation[d[0]] ||
       studio_get(d+25)!=inspector.watch.revision)return ESP_ERR_INVALID_STATE;
    eg_fs_info_t info;
    if(eg_fs_stat(&storage,v.id,name,&info) || info.kind!=EG_FS_FILE)return ESP_ERR_INVALID_ARG;
    return eg_fs_remove(&storage,v.id,name);
}
static esp_err_t studio_files(unsigned op,const uint8_t *d,eg_management_value_t *out)
{
    eg_storage_volume_info_t v;
    char name[32],dest[32];
    size_t n=0;
    uint8_t *b=out->bytes;
    esp_err_t e;
    if(op==ST_CANCEL){studio_cleanup();return ESP_OK;}
    if(!studio_volume(d[0],&v))return ESP_ERR_INVALID_STATE;
    if(transfer19.handle && (transfer19.index!=d[0] || transfer19.revision!=inspector.watch.revision ||
        transfer19.generation!=inspector.watch.generation[d[0]] || studio_due(transfer19.deadline))){
        studio_cleanup();return ESP_ERR_INVALID_STATE;
    }
    if(!transfer19.handle){
        transfer19.index=d[0];transfer19.volume=v.id;
        transfer19.generation=inspector.watch.generation[d[0]];
        transfer19.revision=inspector.watch.revision;
    }
    transfer19.deadline=studio_ms()+15000;
    if(op==ST_LIST){
        if(transfer19.staged)return ESP_ERR_INVALID_STATE;
        if(!d[1] && transfer19.handle){studio_cleanup();return ESP_ERR_INVALID_STATE;}
        if(d[1] && !transfer19.listing)return ESP_ERR_INVALID_STATE;
        if(!transfer19.listing){
            e=eg_fs_dir_open(&storage,ST_OWNER,v.id,"Panel",&transfer19.handle);
            if(e==ESP_ERR_NOT_FOUND){out->length=1;b[0]=0;return ESP_OK;}
            if(e)return e;
            transfer19.listing=true;
        }
        eg_fs_dirent_t entry;
        bool end=false;
        e=eg_fs_dir_next(&storage,ST_OWNER,transfer19.handle,&entry,&end);
        out->length=1;b[0]=0;
        if(e || end){studio_cleanup();return e;}
        b[0]=2;
        if(entry.info.kind==EG_FS_FILE && entry.info.size<=65536 && studio_name((uint8_t *)entry.name,name)){
            b[0]=1;studio_put(b+1,entry.info.size);studio_put(b+5,transfer19.generation);
            studio_put(b+9,transfer19.revision);
            size_t len=strlen(entry.name);memcpy(b+13,entry.name,len);out->length=13+len;
        }
        return ESP_OK;
    }
    if(op==ST_WRITE || op==ST_FINISH){
        if(!transfer19.handle || !transfer19.staged)return ESP_ERR_INVALID_STATE;
        if(op==ST_WRITE){
            if(transfer19.verifying || studio_get(d+1)!=transfer19.pos || !d[5] || d[5]>37 ||
               transfer19.pos+d[5]>transfer19.total)return ESP_ERR_INVALID_ARG;
            e=eg_fs_write(&storage,ST_OWNER,transfer19.handle,d+6,d[5],&n);
            if(e || n!=d[5]){studio_cleanup();return ESP_FAIL;}
            transfer19.pos+=n;transfer19.revision=inspector.watch.revision;
            return ESP_OK;
        }
        if(!transfer19.verifying){
            if(transfer19.pos!=transfer19.total)return ESP_ERR_INVALID_STATE;
            e=eg_fs_close(&storage,ST_OWNER,transfer19.handle);transfer19.handle=0;
            if(e || eg_fs_open(&storage,ST_OWNER,v.id,ST_STAGE,EG_FS_OPEN_READ,&transfer19.handle)){
                studio_cleanup();return ESP_FAIL;
            }
            transfer19.verifying=true;transfer19.pos=0;
            mbedtls_sha256_init(&transfer19.sha);
            if(mbedtls_sha256_starts(&transfer19.sha,0)){studio_cleanup();return ESP_FAIL;}
        }
        uint8_t buffer[256];
        size_t size=inspector_grant(false);
        if(size>sizeof buffer)size=sizeof buffer;
        if(!size || eg_fs_read(&storage,ST_OWNER,transfer19.handle,buffer,size,&n) ||
           mbedtls_sha256_update(&transfer19.sha,buffer,n)){studio_cleanup();return ESP_FAIL;}
        transfer19.pos+=n;b[0]=0;out->length=1;
        if(n)return ESP_OK;
        e=eg_fs_close(&storage,ST_OWNER,transfer19.handle);transfer19.handle=0;
        if(!e && transfer19.pos==transfer19.total && !mbedtls_sha256_finish(&transfer19.sha,buffer) &&
           !memcmp(buffer,d+1,32) && !studio_due(desk.files) && !studio_private() &&
           !eg_fs_rename(&storage,v.id,ST_STAGE,transfer19.name)){
            transfer19.staged=false;b[0]=1;
        }
        studio_cleanup();return b[0]?ESP_OK:ESP_FAIL;
    }
    if(transfer19.handle || !studio_name(d+1,name))return ESP_ERR_INVALID_STATE;
    if(op==ST_BEGIN){
        uint32_t total=studio_get(d+21);
        if(total>65536 || inspector_grant(false)<37)return ESP_ERR_INVALID_ARG;
        eg_fs_info_t info;
        if(eg_fs_stat(&storage,v.id,"Panel",&info)==ESP_ERR_NOT_FOUND &&
           eg_fs_mkdir(&storage,v.id,"Panel"))return ESP_FAIL;
        if(eg_fs_stat(&storage,v.id,name,&info)!=ESP_ERR_NOT_FOUND)return ESP_ERR_INVALID_STATE;
        e=eg_fs_open(&storage,ST_OWNER,v.id,ST_STAGE,EG_FS_OPEN_WRITE|EG_FS_OPEN_CREATE|EG_FS_OPEN_EXCLUSIVE,&transfer19.handle);
        if(e)return e;
        transfer19.revision=inspector.watch.revision;transfer19.total=total;
        transfer19.staged=true;strcpy(transfer19.name,name);
        return ESP_OK;
    }
    if(op==ST_RENAME){
        if(!studio_name(d+21,dest))return ESP_ERR_INVALID_ARG;
        return eg_fs_rename(&storage,v.id,name,dest);
    }
    if(studio_get(d+21)!=transfer19.generation || studio_get(d+25)!=transfer19.revision)return ESP_ERR_INVALID_STATE;
    if(op==ST_DELETE){
        char label[26];snprintf(label,sizeof label,"Del %.19s?",name+6);
        return studio_ask(op,d,label);
    }
    if(op!=ST_READ)return ESP_ERR_NOT_SUPPORTED;
    eg_fs_handle_t handle;
    e=eg_fs_open(&storage,ST_OWNER,v.id,name,EG_FS_OPEN_READ,&handle);
    if(e)return e;
    uint64_t pos=0;
    e=eg_fs_seek(&storage,ST_OWNER,handle,studio_get(d+29),EG_FS_SEEK_SET,&pos);
    if(!e && pos==studio_get(d+29))e=eg_fs_read(&storage,ST_OWNER,handle,b,64,&n);
    if(eg_fs_close(&storage,ST_OWNER,handle))return ESP_FAIL;
    if(!e)out->length=n;
    return e;
}
