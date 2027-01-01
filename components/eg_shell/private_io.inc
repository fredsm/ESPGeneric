/* Only fixed names enter the filesystem. Never accept a path from a record. */

static eg_private_io_t private_store;
static int private_transfer(unsigned volume,const char *path,bool write,void *data,size_t *n){
    eg_inspector_t *x=private_owner;
    if(!x)return EG_BUSY;
    unsigned rev=generation(x,volume);
    if(!rev || x->stage || !x->grant || !x->grant(false))return EG_BUSY;
    uint8_t id=disk_id(x,volume);
    eg_fs_info_t info;
    eg_fs_handle_t h;
    if(write){
        if(!data || !*n || eg_fs_stat(x->fs,id,path,&info)!=ESP_ERR_NOT_FOUND)return EG_DENIED;
        if(eg_fs_stat(x->fs,id,IX_ROOT,&info)==ESP_ERR_NOT_FOUND && eg_fs_mkdir(x->fs,id,IX_ROOT))return EG_IO;
    }else{
        if(eg_fs_stat(x->fs,id,path,&info))return EG_MISSING;
        if(!info.size || info.size>*n)return EG_FULL;
        *n=(size_t)info.size;
    }
    /* A crash can strand an incomplete staging object. Only final names
     * are readable. Never remove or overwrite an unknown pre-existing file. */
    char tmp[48]=IX_ROOT "/.egprivate.tmp";
    if(write && volume){
        for(unsigned i=0;i<8;i++){
            snprintf(tmp,sizeof tmp,IX_ROOT "/.eg-%s-%u.part",priv.book?"vault":"wallet",i);
            esp_err_t e=eg_fs_stat(x->fs,id,tmp,&info);
            if(e==ESP_ERR_NOT_FOUND)break;
            if(e || i==7)return EG_BUSY;
        }
    }
    if(eg_fs_open(x->fs,IX_OWNER,id,write?tmp:path,write?IX_CREATE:EG_FS_OPEN_READ,&h))return EG_IO;
    size_t done=0;
    while(done<*n && rev==generation(x,volume)){
        size_t part=x->grant(false),used=0;
        if(part>*n-done)part=*n-done;
        if(!part)break;
        uint8_t *bytes=(uint8_t*)data+done;
        esp_err_t e=write?eg_fs_write(x->fs,IX_OWNER,h,bytes,part,&used):
                          eg_fs_read(x->fs,IX_OWNER,h,bytes,part,&used);
        if(e || !used)break;
        done+=used;
    }
    if(eg_fs_close(x->fs,IX_OWNER,h) || done!=*n || generation(x,volume)!=rev)goto fail;
    if(write){
        if(eg_fs_stat(x->fs,id,tmp,&info) || info.size!=*n ||
           eg_fs_open(x->fs,IX_OWNER,id,tmp,EG_FS_OPEN_READ,&h))goto fail;
        done=0;
        while(done<*n && generation(x,volume)==rev){
            size_t part=x->grant(false),got=0;
            if(part>sizeof x->verify)part=sizeof x->verify;
            if(part>*n-done)part=*n-done;
            if(!part || eg_fs_read(x->fs,IX_OWNER,h,x->verify,part,&got) || !got ||
               memcmp(x->verify,(uint8_t*)data+done,got))break;
            done+=got;
        }
        eg_wipe(x->verify,sizeof x->verify);
        if(eg_fs_close(x->fs,IX_OWNER,h) || done!=*n || generation(x,volume)!=rev ||
           eg_fs_stat(x->fs,id,path,&info)!=ESP_ERR_NOT_FOUND ||
           generation(x,volume)!=rev || eg_fs_rename(x->fs,id,tmp,path))goto fail;
    }
    return EG_OK;
fail:
    if(write && generation(x,volume)==rev)eg_fs_remove(x->fs,id,tmp);
    return EG_IO;
}
static int private_backend(unsigned slot,bool write,void *data,size_t *size){
    if(slot<4 || !priv.sd_backup)return private_store(slot,write,data,size);
    return private_transfer(1,slot==4?"User/wallet.egb":"User/vault.egb",write,data,size);
}
