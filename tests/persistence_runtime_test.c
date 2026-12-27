#include "eg_persist.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define WIRE_MAX (EG_PERSIST_MAX + 17)
typedef struct {
    uint8_t data[WIRE_MAX];
    size_t length, pos, chunk;
    unsigned opens, closes, calls;
    bool mounted, writable, exists, open, writing;
    esp_err_t read_error, write_error, close_error;
    bool zero_read, zero_write;
} fake_t;

static esp_err_t mount_cb(void *ctx, bool writable)
{
    fake_t *f=ctx; assert(!f->mounted); f->mounted=true; f->writable=writable;
    return ESP_OK;
}
static esp_err_t unmount_cb(void *ctx)
{
    fake_t *f=ctx; assert(f->mounted && !f->open); f->mounted=false; return ESP_OK;
}
static const eg_storage_ops_t mount_ops={mount_cb,unmount_cb};

static esp_err_t open_cb(void *ctx, const char *path, uint8_t mode, uintptr_t *h)
{
    fake_t *f=ctx; ++f->opens;
    assert(f->mounted && !strcmp(path,"record"));
    if (f->open) return ESP_ERR_INVALID_STATE;
    if ((mode & EG_FS_OPEN_EXCLUSIVE) && f->exists) return ESP_ERR_INVALID_STATE;
    if (!f->exists && !(mode & EG_FS_OPEN_CREATE)) return ESP_ERR_NOT_FOUND;
    if (mode & EG_FS_OPEN_WRITE) {
        assert(f->writable);
        if (!f->exists || (mode & EG_FS_OPEN_TRUNCATE)) f->length=0;
        f->exists=true;
    }
    f->open=true; f->writing=(mode & EG_FS_OPEN_WRITE)!=0; f->pos=0; *h=1;
    return ESP_OK;
}
static esp_err_t close_cb(void *ctx, uintptr_t h)
{
    fake_t *f=ctx; assert(f->open && h==1); ++f->closes;
    if (f->close_error) return f->close_error;
    f->open=false; return ESP_OK;
}
static esp_err_t read_cb(void *ctx, uintptr_t h, void *p,size_t n,size_t *done)
{
    fake_t *f=ctx; assert(f->open && !f->writing && h==1 && n<=EG_FS_IO_MAX); ++f->calls;
    if (f->zero_read) { *done=0; return ESP_OK; }
    if (n>f->length-f->pos) n=f->length-f->pos;
    if (n>f->chunk) n=f->chunk;
    memcpy(p,f->data+f->pos,n); f->pos+=n; *done=n;
    return f->read_error;
}
static esp_err_t write_cb(void *ctx,uintptr_t h,const void *p,size_t n,size_t *done)
{
    fake_t *f=ctx; assert(f->open && f->writing && h==1 && n<=EG_FS_IO_MAX); ++f->calls;
    if (f->zero_write) { *done=0; return ESP_OK; }
    if (n>f->chunk) n=f->chunk;
    assert(n<=sizeof(f->data)-f->pos);
    memcpy(f->data+f->pos,p,n); f->pos+=n; f->length=f->pos; *done=n;
    return f->write_error;
}
static esp_err_t seek_cb(void *c,uintptr_t h,int64_t off,eg_fs_whence_t w,uint64_t *pos)
{ (void)c;(void)h;(void)off;(void)w;(void)pos; return ESP_ERR_NOT_SUPPORTED; }
static esp_err_t dir_open_cb(void *c,const char *p,uintptr_t *h)
{ (void)c;(void)p;(void)h; return ESP_ERR_NOT_SUPPORTED; }
static esp_err_t dir_next_cb(void *c,uintptr_t h,eg_fs_dirent_t *e,bool *end)
{ (void)c;(void)h;(void)e;(void)end; return ESP_ERR_NOT_SUPPORTED; }
static esp_err_t stat_cb(void *c,const char *p,eg_fs_info_t *i)
{ (void)c;(void)p;(void)i; return ESP_ERR_NOT_SUPPORTED; }
static esp_err_t mutate_cb(void *c,const char *p)
{ (void)c;(void)p; return ESP_ERR_NOT_SUPPORTED; }
static esp_err_t rename_cb(void *c,const char *p,const char *q)
{ (void)c;(void)p;(void)q; return ESP_ERR_NOT_SUPPORTED; }
static const eg_fs_ops_t fs={
    .file_open=open_cb,.file_close=close_cb,.read=read_cb,.write=write_cb,.seek=seek_cb,
    .dir_open=dir_open_cb,.dir_close=close_cb,.dir_next=dir_next_cb,.stat=stat_cb,
    .mkdir=mutate_cb,.remove=mutate_cb,.rename=rename_cb
};

static void check_load(eg_storage_t *s, uint32_t schema, esp_err_t expected)
{
    uint8_t out[3]={1,2,3};
    assert(eg_persist_load(s,1,1,"record",schema,out,sizeof(out))==expected);
    if (expected) assert(!out[0] && !out[1] && !out[2]);
    else assert(!memcmp(out,"abc",3));
}

int main(void)
{
    eg_storage_t s={0};
    eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_STORAGE));
    fake_t f[2]={{.chunk=3},{.chunk=7}};
    const eg_storage_provider_t p[]={
        {.id=1,.kind=EG_STORAGE_FLASH,.capabilities=EG_STORAGE_READ|EG_STORAGE_WRITE,
         .ops=&mount_ops,.context=&f[0],.filesystem=&fs},
        {.id=2,.kind=EG_STORAGE_SDMMC,.capabilities=EG_STORAGE_READ|EG_STORAGE_WRITE,
         .ops=&mount_ops,.context=&f[1],.filesystem=&fs}
    };
    eg_event_bus_t events; eg_events_init(&events);
    assert(eg_storage_init(&s,p,2,&caps,&events)==ESP_OK);
    assert(eg_persist_save(&s,1,1,"record",7,"abc",3,false)==ESP_ERR_INVALID_STATE);
    assert(!f[0].opens);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,true)==ESP_OK);
    assert(eg_persist_save(&s,EG_STORAGE_NO_OWNER,1,"record",7,"abc",3,false)==ESP_ERR_INVALID_ARG);
    assert(eg_persist_save(&s,1,1,"../record",7,"abc",3,false)==ESP_ERR_INVALID_ARG);
    assert(eg_persist_save(&s,1,1,"record",0,"abc",3,false)==ESP_ERR_INVALID_ARG);
    assert(eg_persist_save(&s,1,1,"record",7,"abc",0,false)==ESP_ERR_INVALID_ARG);
    assert(eg_persist_save(&s,1,1,"record",7,"abc",EG_PERSIST_MAX+1,false)==ESP_ERR_INVALID_ARG);
    assert(!f[0].opens);
    check_load(&s,7,ESP_ERR_NOT_FOUND);
    assert(eg_persist_save(&s,1,1,"record",7,"abc",3,false)==ESP_OK);
    const uint8_t golden[]={0x45,0x47,0x50,0x31,7,0,0,0,3,0,0,0,0xf4,0x41,0x6b,0x5e,'a','b','c'};
    assert(f[0].length==sizeof(golden) && !memcmp(f[0].data,golden,sizeof(golden)));
    check_load(&s,7,ESP_OK);
    assert(eg_persist_save(&s,2,1,"record",7,"xyz",3,false)==ESP_ERR_INVALID_STATE);
    check_load(&s,7,ESP_OK); /* exclusive create never replaces */
    check_load(&s,8,ESP_ERR_INVALID_VERSION);
    f[0].data[0]^=1; check_load(&s,7,ESP_ERR_INVALID_RESPONSE); f[0].data[0]^=1;
    f[0].data[8]^=1; check_load(&s,7,ESP_ERR_INVALID_SIZE); f[0].data[8]^=1;
    f[0].data[17]^=1; check_load(&s,7,ESP_ERR_INVALID_CRC); f[0].data[17]^=1;
    --f[0].length; check_load(&s,7,ESP_ERR_INVALID_SIZE); ++f[0].length;
    f[0].length=9; check_load(&s,7,ESP_ERR_INVALID_SIZE); f[0].length=sizeof(golden);
    ++f[0].length; check_load(&s,7,ESP_ERR_INVALID_SIZE); --f[0].length;
    f[0].zero_read=true; check_load(&s,7,ESP_ERR_INVALID_SIZE); f[0].zero_read=false;
    f[0].read_error=ESP_FAIL; check_load(&s,7,ESP_FAIL); f[0].read_error=ESP_OK;
    assert(!f[0].open);
    assert(eg_storage_unmount(&s,1)==ESP_OK && eg_storage_mount(&s,1,false)==ESP_OK);
    check_load(&s,7,ESP_OK);
    assert(eg_persist_save(&s,1,1,"record",7,"abc",3,true)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_storage_unmount(&s,1)==ESP_OK && eg_storage_mount(&s,1,true)==ESP_OK);
    f[0].zero_write=true;
    assert(eg_persist_save(&s,1,1,"record",7,"abc",3,true)==ESP_FAIL && !f[0].open);
    f[0].zero_write=false; check_load(&s,7,ESP_ERR_INVALID_SIZE);
    f[0].write_error=ESP_FAIL;
    assert(eg_persist_save(&s,1,1,"record",7,"abc",3,true)==ESP_FAIL && !f[0].open);
    f[0].write_error=ESP_OK; check_load(&s,7,ESP_ERR_INVALID_SIZE);
    assert(eg_persist_save(&s,1,1,"record",7,"abc",3,true)==ESP_OK);
    check_load(&s,7,ESP_OK);

    static uint8_t large[EG_PERSIST_MAX], out[EG_PERSIST_MAX];
    for (size_t n=0;n<sizeof(large);++n) large[n]=(uint8_t)n;
    assert(eg_persist_save(&s,2,2,"record",42,large,sizeof(large),false)==ESP_OK);
    assert(eg_persist_load(&s,2,2,"record",42,out,sizeof(out))==ESP_OK && !memcmp(large,out,sizeof(out)));
    eg_storage_volume_info_t info;
    assert(eg_storage_volume_info(&s,0,&info)==ESP_OK && !info.handles);
    assert(eg_storage_volume_info(&s,1,&info)==ESP_OK && !info.handles);
    /* Operation succeeded but close failed, so load output cannot be used.
     * The other volume remains mounted and usable. */
    f[0].close_error=ESP_ERR_INVALID_STATE; check_load(&s,7,ESP_ERR_INVALID_STATE);
    assert(eg_storage_volume_info(&s,0,&info)==ESP_OK && info.handles==1 &&
           info.status.state==EG_VOLUME_QUARANTINED);
    assert(eg_persist_load(&s,2,2,"record",42,out,sizeof(out))==ESP_OK);
    f[1].write_error=ESP_FAIL; f[1].close_error=ESP_ERR_INVALID_STATE;
    assert(eg_persist_save(&s,2,2,"record",42,large,sizeof(large),true)==ESP_FAIL);
    assert(eg_storage_volume_info(&s,1,&info)==ESP_OK && info.handles==1 &&
           info.status.state==EG_VOLUME_QUARANTINED &&
           info.status.error==ESP_FAIL && info.status.cleanup_error==ESP_ERR_INVALID_STATE);
    assert(eg_storage_shutdown(&s)==ESP_ERR_INVALID_STATE);
    assert(f[0].open && f[1].open && !s.mounted && !caps.ready);
    puts("Persistence wire format, bounded short I/O, error and isolation tests passed");
    return 0;
}
