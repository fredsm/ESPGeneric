/* Memory-only FAT substitute. No path from the UI reaches a host filesystem. */
#include "eg_fs.h"
#include <ctype.h>
typedef struct {char path[256];unsigned n;bool dir;unsigned char bytes[262144];} node_t;
typedef struct {node_t *file;unsigned pos;} cursor_t;
typedef struct {node_t nodes[32];cursor_t cursors[4];bool online,readonly;} disk_t;
static disk_t disks[2];
static eg_storage_t volumes;
static node_t *lookup(disk_t *d,const char *path)
{
    for(unsigned i=0;i<32;i++){
        const char *a=d->nodes[i].path,*b=path;
        while(*a && tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}
        if(!*a && !*b)return &d->nodes[i];
    }
    return NULL;
}
static node_t *add_node(disk_t *d,const char *path,bool folder)
{
    if(d->readonly || lookup(d,path))return NULL;
    char parent[256];strcpy(parent,path);
    char *slash=strrchr(parent,'/');
    if(slash){
        *slash=0;node_t *p=lookup(d,parent);
        if(!p || !p->dir)return NULL;
    }
    node_t *f=lookup(d,"");
    if(f){memset(f,0,sizeof(*f));strcpy(f->path,path);f->dir=folder;}
    return f;
}
static esp_err_t mount_disk(void *c,bool write)
{
    disk_t *d=c;return d->online && !(write && d->readonly)?ESP_OK:ESP_FAIL;
}
static esp_err_t open_node(void *c,const char *path,uint8_t mode,uintptr_t *out)
{
    disk_t *d=c;
    node_t *f=lookup(d,path);
    if(!d->online || (f && (mode&EG_FS_OPEN_EXCLUSIVE)))return ESP_FAIL;
    if(!f && (mode&EG_FS_OPEN_CREATE))f=add_node(d,path,false);
    if(!f || f->dir!=(mode==0))return ESP_ERR_NOT_FOUND;
    for(int i=0;i<4;i++)if(!d->cursors[i].file){
        d->cursors[i]=(cursor_t){f,(mode&EG_FS_OPEN_APPEND)?f->n:0};*out=(uintptr_t)&d->cursors[i];return ESP_OK;
    }
    return ESP_ERR_NO_MEM;
}
static esp_err_t open_dir(void *c,const char *p,uintptr_t *out){return open_node(c,p,0,out);}
static esp_err_t done_node(void *c,uintptr_t h){(void)c;((cursor_t*)h)->file=NULL;return ESP_OK;}
static esp_err_t read_node(void *c,uintptr_t h,void *p,size_t n,size_t *out)
{
    cursor_t *r=(cursor_t*)h;
    if(!((disk_t*)c)->online)return ESP_FAIL;
    if(n>r->file->n-r->pos)n=r->file->n-r->pos;
    memcpy(p,r->file->bytes+r->pos,n);*out=n;r->pos+=n;return ESP_OK;
}
static unsigned backup_fault;
static esp_err_t write_node(void *c,uintptr_t h,const void *p,size_t n,size_t *out)
{
    cursor_t *r=(cursor_t*)h;disk_t *d=c;
    if(!d->online || d->readonly || write_fault || n>sizeof(r->file->bytes)-r->pos || quota<16)return ESP_FAIL;
    if(backup_fault==1){
        if(r->pos){backup_fault=0;return ESP_FAIL;}
        if(n>7)n=7;
    }
    memcpy(r->file->bytes+r->pos,p,n);*out=n;r->pos+=n;r->file->n=r->pos;return ESP_OK;
}
static esp_err_t seek_node(void *c,uintptr_t h,int64_t offset,eg_fs_whence_t whence,uint64_t *pos)
{
    (void)c;cursor_t *r=(cursor_t*)h;
    if(whence!=EG_FS_SEEK_SET || offset<0 || offset>r->file->n)return ESP_ERR_INVALID_ARG;
    *pos=r->pos=(unsigned)offset;return ESP_OK;
}
static esp_err_t stat_node(void *c,const char *p,eg_fs_info_t *v)
{
    node_t *f=lookup(c,p);
    if(!f)return ESP_ERR_NOT_FOUND;
    *v=(eg_fs_info_t){f->n,f->dir?EG_FS_DIRECTORY:EG_FS_FILE};return ESP_OK;
}
static bool child(const char *parent,const char *path)
{
    size_t n=strlen(parent);return !strncmp(parent,path,n) && path[n]=='/';
}
static esp_err_t next_node(void *c,uintptr_t h,eg_fs_dirent_t *e,bool *end)
{
    cursor_t *r=(cursor_t*)h;const char *p=r->file->path;
    while(r->pos<32){
        node_t *f=&((disk_t*)c)->nodes[r->pos++];
        if(!child(p,f->path))continue;
        const char *name=f->path+strlen(p)+1;
        if(strchr(name,'/'))continue;
        strcpy(e->name,name);*end=false;return stat_node(c,f->path,&e->info);
    }
    *end=true;return ESP_OK;
}
static esp_err_t folder_node(void *c,const char *p){return add_node(c,p,true)?ESP_OK:ESP_FAIL;}
static esp_err_t change_node(void *c,const char *p,const char *to)
{
    disk_t *d=c;node_t *f=lookup(d,p);
    if(backup_fault==2 && to){backup_fault=0;return ESP_FAIL;}
    if(!f || d->readonly || write_fault || (to && lookup(d,to)))return ESP_FAIL;
    for(unsigned i=0;i<32;i++)if(child(p,d->nodes[i].path) &&
        (!to || strlen(to)+strlen(d->nodes[i].path+strlen(p))>255))return ESP_FAIL;
    if(to)for(unsigned i=0;i<32;i++)if(child(p,d->nodes[i].path)){
        char tmp[256];strcpy(tmp,to);strcat(tmp,d->nodes[i].path+strlen(p));strcpy(d->nodes[i].path,tmp);
    }
    strcpy(f->path,to?to:"");return ESP_OK;
}
static esp_err_t delete_node(void *c,const char *p){return change_node(c,p,NULL);}
static esp_err_t space_node(void *c,uint64_t *total,uint64_t *avail,uint64_t *limit)
{
    disk_t *d=c;*total=*avail=32*8192;
    for(unsigned i=0;i<32;i++)if(d->nodes[i].path[0])*avail=d->nodes[i].n>*avail?0:*avail-d->nodes[i].n;
    *limit=d->readonly || quota<16?0:*avail>8192?*avail-8192:0;return ESP_OK;
}
static void seed_disk(unsigned i)
{
    disk_t *d=disks+i;memset(d,0,sizeof(*d));d->online=true;
    assert(add_node(d,"User",true));
    node_t *f=add_node(d,i?"User/card.txt":"User/hello.txt",false);
    f->n=sprintf((char*)f->bytes,"Welcome to ESPGeneric.\n%s storage",i?"Card":"Internal");
    assert(add_node(d,"User/Notes",true));
    if(!i){
        f=add_node(d,"User/sample.bin",false);
        for(unsigned j=0;j<8192;j++)f->bytes[j]=j;
        f->n=8192;
        assert(add_node(d,"User/empty",false));
        assert(add_node(d,"User/Notes/log.txt",false));
    }
}
static esp_err_t detach_disk(void *c){(void)c;return ESP_OK;}
static void setup_disks(void)
{
    static const eg_storage_ops_t ops={mount_disk,detach_disk};
    static const eg_fs_ops_t fs={open_node,done_node,read_node,write_node,seek_node,open_dir,
        done_node,next_node,stat_node,folder_node,delete_node,change_node,space_node};
    static const eg_storage_provider_t providers[]={
        {&ops,disks,1,EG_STORAGE_FLASH,3,&fs,NULL},
        {&ops,disks+1,2,EG_STORAGE_SDMMC,7,&fs,NULL}};
    volumes=(eg_storage_t){0};
    eg_storage_watch=NULL;
    seed_disk(0);
    assert(!eg_storage_init(&volumes,providers,2,&caps,NULL));
    assert(!eg_storage_mount(&volumes,1,true));
}
