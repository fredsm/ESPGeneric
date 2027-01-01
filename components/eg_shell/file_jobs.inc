/* Callisto sd_manager.cpp 38e51cb: one pending job, owner polling and
 * generation checks. ESPGeneric providers must stay on the storage owner. */
#define IX_CREATE (EG_FS_OPEN_WRITE|EG_FS_OPEN_CREATE|EG_FS_OPEN_EXCLUSIVE)
#define IX_ROOT "User"
#define IX_TEMP "/.egcopy.tmp"
static unsigned disk_index(eg_inspector_t *x,unsigned volume)
{
    for(unsigned i=0;i<x->fs->count;i++)
        if((x->fs->providers[i].kind!=EG_STORAGE_FLASH)==volume)return i;
    return EG_STORAGE_VOLUME_LIMIT;
}
static uint8_t disk_id(eg_inspector_t *x,unsigned volume)
{
    unsigned i=disk_index(x,volume);
    return i<x->fs->count?x->fs->providers[i].id:EG_STORAGE_NO_VOLUME;
}
static uint32_t generation(eg_inspector_t *x,unsigned volume)
{
    unsigned i=disk_index(x,volume);
    return i<x->fs->count && x->fs->volumes[i].state==EG_VOLUME_MOUNTED?x->watch.generation[i]:0;
}
static const char *disk_state(eg_inspector_t *x,unsigned volume)
{
    const eg_volume_status_t *v=eg_storage_status(x->fs,disk_id(x,volume));
    if(!v)return "Unavailable";
    if(v->state==EG_VOLUME_QUARANTINED)return "Quarantined";
    if(v->state!=EG_VOLUME_MOUNTED)return v->error?"Mount failed":"Unmounted";
    return v->writable?"Ready":"Read only";
}
static bool measure(eg_inspector_t *x)
{
    unsigned i=disk_index(x,x->volume);
    x->known=false;
    if(!generation(x,x->volume) || x->fs->busy)return false;
    const eg_storage_provider_t *p=x->fs->providers+i;
    if(!p->filesystem)return false;
    if(p->filesystem->space){
        x->fs->busy=true;
        x->known=!p->filesystem->space(p->context,&x->total,&x->available,&x->quota);
        x->fs->busy=false;
        if(!x->fs->volumes[i].writable)x->quota=0;
    }
    return true;
}
static bool user_name(const char *name)
{
    if(!eg_fs_path_valid(name,false) || strchr(name,'/') || strchr(name,'~') || name[0]=='.')return false;
    char base[6]={0};
    for(unsigned i=0;i<5 && name[i] && name[i]!='.';i++)
        base[i]=name[i]>='a' && name[i]<='z'?name[i]-32:name[i];
    if(!strcmp(base,"AUX") || !strcmp(base,"CON") || !strcmp(base,"NUL") || !strcmp(base,"PRN"))return false;
    return !((!strncmp(base,"COM",3)||!strncmp(base,"LPT",3)) && base[3]>='0' && base[3]<='9' && !base[4]);
}
static bool join_user(char *out,const char *dir,const char *name)
{
    if(!user_name(name) || strlen(dir)+strlen(name)+1>EG_FS_PATH_MAX)return false;
    strcpy(out,dir);strcat(out,"/");strcat(out,name);return true;
}
static bool current_media(eg_inspector_t *x)
{
    return x->generation && generation(x,x->volume)==x->generation && x->revision==x->watch.revision;
}
static esp_err_t list_user(eg_inspector_t *x,unsigned limit)
{
    x->count=0;x->more=false;x->orphan=false;x->generation=0;
    if(!measure(x))return ESP_ERR_INVALID_STATE;
    x->generation=generation(x,x->volume);x->revision=x->watch.revision;
    if(strlen(x->dir)+sizeof(IX_TEMP)<=sizeof(x->temp)){
        eg_fs_info_t info;
        strcpy(x->temp,x->dir);strcat(x->temp,IX_TEMP);
        x->orphan=!eg_fs_stat(x->fs,disk_id(x,x->volume),x->temp,&info) && info.kind==EG_FS_FILE;
    }
    eg_fs_handle_t h;
    esp_err_t e=eg_fs_dir_open(x->fs,IX_OWNER,disk_id(x,x->volume),x->dir,&h);
    if(e)return e;
    for(unsigned seen=0;;){
        eg_fs_dirent_t v;bool end=false;
        e=eg_fs_dir_next(x->fs,IX_OWNER,h,&v,&end);
        if(e || end)break;
        if(!user_name(v.name) || (x->filter && x->filter!=v.info.kind))continue;
        if(seen++<x->offset)continue;
        if(x->count==limit){x->more=true;break;}
        unsigned j=x->count++;
        while(x->sort && j && strcmp(x->page[j-1].name,v.name)>0){x->page[j]=x->page[j-1];j--;}
        x->page[j]=v;
    }
    esp_err_t close=eg_fs_close(x->fs,IX_OWNER,h);
    return e?e:close;
}
static esp_err_t read_preview(eg_inspector_t *x)
{
    if(!current_media(x) || x->position>INT64_MAX)return ESP_ERR_INVALID_STATE;
    eg_fs_handle_t h;size_t n=0;uint64_t at;
    esp_err_t e=eg_fs_open(x->fs,IX_OWNER,disk_id(x,x->volume),x->path,EG_FS_OPEN_READ,&h);
    if(e)return e;
    if(x->position)e=eg_fs_seek(x->fs,IX_OWNER,h,x->position,EG_FS_SEEK_SET,&at);
    if(!e)e=eg_fs_read(x->fs,IX_OWNER,h,x->data,x->hex?24:72,&n);
    esp_err_t close=eg_fs_close(x->fs,IX_OWNER,h);
    x->preview[0]=0;
    if(e || close)return e?e:close;
    for(unsigned i=0;i<n;i++){
        unsigned c=x->data[i];
        if(x->hex)snprintf(x->preview+i*3,4,"%02X ",c);
        else x->preview[i]=c>=32 && c<=126?(char)c:'.';
    }
    x->preview[x->hex?n*3:n]=0;
    x->more=x->position+n<x->selected.size && n;
    return ESP_OK;
}
static esp_err_t exact_io(eg_inspector_t *x,uint8_t id,const char *path,bool write,void *p,size_t n)
{
    eg_fs_handle_t h;
    esp_err_t e=eg_fs_open(x->fs,IX_OWNER,id,path,write?IX_CREATE:EG_FS_OPEN_READ,&h);
    if(e)return e;
    size_t done=0;
    while(!e && done<n){
        size_t count=0;
        e=write?eg_fs_write(x->fs,IX_OWNER,h,(uint8_t*)p+done,n-done,&count):
                eg_fs_read(x->fs,IX_OWNER,h,(uint8_t*)p+done,n-done,&count);
        if(!count)e=ESP_FAIL;
        done+=count;
    }
    esp_err_t close=eg_fs_close(x->fs,IX_OWNER,h);
    return e?e:close;
}
static esp_err_t exchange(eg_inspector_t *x,unsigned volume,const char *file,bool write,void *p,size_t n)
{
    if(x->stage || !generation(x,volume) || n>sizeof(x->verify))return ESP_ERR_INVALID_STATE;
    uint8_t id=disk_id(x,volume);
    eg_fs_info_t info;
    if(!write){
        esp_err_t e=eg_fs_stat(x->fs,id,file,&info);
        if(e || info.size!=n)return e?e:ESP_ERR_INVALID_SIZE;
        return exact_io(x,id,file,false,p,n);
    }
    if(eg_fs_stat(x->fs,id,IX_ROOT,&info)==ESP_ERR_NOT_FOUND && eg_fs_mkdir(x->fs,id,IX_ROOT))return ESP_FAIL;
    if(eg_fs_stat(x->fs,id,file,&info)!=ESP_ERR_NOT_FOUND)return ESP_ERR_INVALID_STATE;
    /* Use the same reserved staging name and explicit orphan recovery UI. */
    const char *tmp=IX_ROOT IX_TEMP;
    esp_err_t e=exact_io(x,id,tmp,true,p,n);
    if(!e)e=exact_io(x,id,tmp,false,x->verify,n);
    if(!e && memcmp(p,x->verify,n))e=ESP_FAIL;
    return e?e:eg_fs_rename(x->fs,id,tmp,file);
}
esp_err_t eg_inspector_exchange(eg_inspector_t *x,bool write,void *p,size_t n)
{
    char file[32];snprintf(file,sizeof(file),"User/layout%u.eg",x->slot+1);
    return exchange(x,x->exchange,file,write,p,n);
}
static void finish_job(eg_inspector_t *x,const char *result)
{
    bool cleanup=eg_fs_close_owner(x->fs,IX_OWNER)!=ESP_OK;
    if(x->stage && current_media(x) && eg_fs_remove(x->fs,disk_id(x,x->volume),x->temp))cleanup=true;
    x->result=cleanup?"Check temporary file":result;
    x->stage=0;x->pending=false;
}
void eg_inspector_stop(eg_inspector_t *x)
{
    if(x->stage)finish_job(x,"Cancelled");
    x->pending=false;
}
static const char *start_job(eg_inspector_t *x)
{
    if(!current_media(x) || generation(x,x->source_volume)!=x->source_generation)return "Media changed";
    const char *leaf=strrchr(x->from,'/');
    if(!leaf || !join_user(x->path,x->dir,leaf+1))return "Invalid destination";
    uint8_t dst=disk_id(x,x->volume),src=disk_id(x,x->source_volume);
    eg_fs_info_t v;
    if(eg_fs_stat(x->fs,dst,x->path,&v)!=ESP_ERR_NOT_FOUND)return "Name already used";
    if(x->move && dst==src)return eg_fs_rename(x->fs,src,x->from,x->path)?"Move failed":"Moved";
    if(!measure(x) || (x->known && x->quota<x->length))return "Insufficient space";
    if(strlen(x->dir)+12>255)return "Path too long";
    strcpy(x->temp,x->dir);strcat(x->temp,IX_TEMP);
    if(eg_fs_open(x->fs,IX_OWNER,src,x->from,EG_FS_OPEN_READ,&x->input))return "Source unavailable";
    if(eg_fs_open(x->fs,IX_OWNER,dst,x->temp,IX_CREATE,&x->output)){
        eg_fs_close_owner(x->fs,IX_OWNER);return "Check staging file";
    }
    x->revision=x->watch.revision;x->stage=1;x->position=0;x->pending=false;
    return NULL;
}
/* One bounded chunk per owner iteration. Re-read both streams before publish. */
static void poll_job(eg_inspector_t *x,bool low)
{
    if(!current_media(x) || generation(x,x->source_volume)!=x->source_generation){
        finish_job(x,"Media or files changed");return;
    }
    size_t grant=x->grant(low);
    if(!grant || low)return;
    if(grant>sizeof(x->data))grant=sizeof(x->data);
    if(x->length-x->position<grant)grant=x->length-x->position;
    size_t n=0,m=0;
    if(grant){
        if(eg_fs_read(x->fs,IX_OWNER,x->input,x->data,grant,&n) || !n){finish_job(x,"Read failed");return;}
        esp_err_t e=x->stage==1?eg_fs_write(x->fs,IX_OWNER,x->output,x->data,n,&m):
            eg_fs_read(x->fs,IX_OWNER,x->output,x->verify,n,&m);
        x->revision=x->watch.revision;
        if(e || m!=n || (x->stage==2 && memcmp(x->data,x->verify,n))){finish_job(x,"Transfer failed");return;}
        x->position+=n;
        if(x->position<x->length)return;
    }
    if(eg_fs_close_owner(x->fs,IX_OWNER)){finish_job(x,"Close failed");return;}
    uint8_t dst=disk_id(x,x->volume),src=disk_id(x,x->source_volume);
    if(x->stage==1){
        x->stage=2;x->position=0;
        if(eg_fs_open(x->fs,IX_OWNER,src,x->from,EG_FS_OPEN_READ,&x->input) ||
           eg_fs_open(x->fs,IX_OWNER,dst,x->temp,EG_FS_OPEN_READ,&x->output))finish_job(x,"Verify open failed");
        return;
    }
    eg_fs_info_t v;
    if(eg_fs_stat(x->fs,dst,x->temp,&v) || v.size!=x->length ||
       eg_fs_stat(x->fs,src,x->from,&v) || v.size!=x->length ||
       eg_fs_rename(x->fs,dst,x->temp,x->path)){finish_job(x,"Publish failed");return;}
    x->stage=0;
    x->result=!x->move?"Copy verified":eg_fs_remove(x->fs,src,x->from)?"Copied, source kept":"Move verified";
}
