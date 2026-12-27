#include "eg_fs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    eg_storage_t *s;
    uint8_t id;
    bool mounted;
    unsigned calls, closes, unmounts, next, listing;
    uint32_t held;
    esp_err_t open_error, close_error, transfer_error;
    bool partial_open, zero_success, bad_count, bad_dir;
} fake_t;

static unsigned close_order[16], close_count;

static esp_err_t mount_cb(void *context, bool writable)
{
    fake_t *f = context;
    (void)writable;
    assert(!f->mounted);
    f->mounted = true;
    return ESP_OK;
}
static esp_err_t unmount_cb(void *context)
{
    fake_t *f = context;
    assert(f->mounted && !f->held);
    f->mounted = false;
    ++f->unmounts;
    return ESP_OK;
}
static const eg_storage_ops_t mount_ops = {mount_cb, unmount_cb};

static void guarded(fake_t *f)
{
    assert(f->mounted && f->s->busy);
    ++f->calls;
    eg_fs_handle_t h = 1;
    assert(eg_fs_open(f->s, 1, f->id, "nested", EG_FS_OPEN_READ, &h) == ESP_ERR_INVALID_STATE);
    assert(h == EG_FS_INVALID_HANDLE);
    assert(eg_storage_unmount(f->s, f->id) == ESP_ERR_INVALID_STATE);
    assert(eg_storage_shutdown(f->s) == ESP_ERR_INVALID_STATE);
    assert(eg_fs_close_owner(f->s,1)==ESP_ERR_INVALID_STATE);
}
static esp_err_t make_open(fake_t *f, uintptr_t *native)
{
    guarded(f);
    if (f->zero_success) return ESP_OK;
    if (!f->open_error || f->partial_open) {
        assert(f->next < 30);
        *native = ++f->next;
        f->held |= UINT32_C(1) << *native;
    }
    return f->open_error;
}
static esp_err_t open_cb(void *context, const char *path, uint8_t mode, uintptr_t *native)
{
    assert(path && *path && mode);
    return make_open(context, native);
}
static esp_err_t dir_open_cb(void *context, const char *path, uintptr_t *native)
{
    fake_t *f = context;
    assert(path);
    f->listing = 0;
    return make_open(f, native);
}
static esp_err_t close_cb(void *context, uintptr_t native)
{
    fake_t *f = context;
    guarded(f);
    assert(native && native < 31 && (f->held & (UINT32_C(1) << native)));
    ++f->closes;
    assert(close_count < sizeof(close_order) / sizeof(close_order[0]));
    close_order[close_count++] = (unsigned)f->id * 100 + (unsigned)native;
    if (!f->close_error) f->held &= ~(UINT32_C(1) << native);
    return f->close_error;
}
static esp_err_t read_cb(void *context, uintptr_t native, void *buf, size_t length, size_t *done)
{
    fake_t *f = context;
    guarded(f);
    assert(f->held & (UINT32_C(1) << native));
    memset(buf, 'x', length / 2);
    *done = f->bad_count ? length + 1 : length / 2;
    return f->transfer_error;
}
static esp_err_t write_cb(void *context, uintptr_t native, const void *buf, size_t length, size_t *done)
{
    fake_t *f = context;
    guarded(f);
    assert(buf && (f->held & (UINT32_C(1) << native)));
    *done = length / 2;
    return f->transfer_error;
}
static esp_err_t seek_cb(void *context, uintptr_t native, int64_t offset,
                         eg_fs_whence_t whence, uint64_t *position)
{
    fake_t *f = context;
    guarded(f);
    assert(f->held & (UINT32_C(1) << native));
    *position = whence == EG_FS_SEEK_SET ? (uint64_t)offset : 123;
    return ESP_OK;
}
static esp_err_t next_cb(void *context, uintptr_t native, eg_fs_dirent_t *entry, bool *end)
{
    fake_t *f = context;
    guarded(f);
    assert(f->held & (UINT32_C(1) << native));
    if (f->bad_dir) {
        memset(entry->name, 'x', sizeof(entry->name));
        entry->info.kind = EG_FS_FILE;
    } else if (f->listing++ == 0) {
        strcpy(entry->name, "example.txt");
        entry->info = (eg_fs_info_t){.kind=EG_FS_FILE, .size=42};
    } else *end = true;
    return ESP_OK;
}
static esp_err_t stat_cb(void *context, const char *path, eg_fs_info_t *info)
{
    guarded(context);
    *info = (eg_fs_info_t){.kind=*path ? EG_FS_FILE : EG_FS_DIRECTORY, .size=42};
    return ESP_OK;
}
static esp_err_t mutate_cb(void *context, const char *path)
{
    guarded(context);
    assert(*path);
    return ESP_OK;
}
static esp_err_t rename_cb(void *context, const char *from, const char *to)
{
    assert(*to);
    return mutate_cb(context, from);
}
static const eg_fs_ops_t fs = {
    .file_open=open_cb, .file_close=close_cb, .read=read_cb, .write=write_cb, .seek=seek_cb,
    .dir_open=dir_open_cb, .dir_close=close_cb, .dir_next=next_cb, .stat=stat_cb,
    .mkdir=mutate_cb, .remove=mutate_cb, .rename=rename_cb,
};

static void setup(eg_storage_t *s, eg_capabilities_t *caps, fake_t f[2],
                  eg_storage_provider_t p[2])
{
    assert(eg_capabilities_init(caps, 0, 0, EG_CAP_STORAGE));
    close_count = 0;
    for (unsigned i=0;i<2;++i) {
        f[i] = (fake_t){.s=s, .id=(uint8_t)(i+1)};
        p[i] = (eg_storage_provider_t){.ops=&mount_ops, .context=&f[i], .id=f[i].id,
            .kind=EG_STORAGE_FLASH, .capabilities=EG_STORAGE_READ|EG_STORAGE_WRITE, .filesystem=&fs};
    }
}

static void paths_modes_and_handles(void)
{
    eg_storage_t s={0};
    eg_capabilities_t caps;
    fake_t f[2];
    eg_storage_provider_t p[2];
    setup(&s,&caps,f,p);
    assert(eg_storage_init(&s,p,2,&caps, NULL)==ESP_OK);
    eg_fs_handle_t a=1,b,c,d,tmp;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&a)==ESP_ERR_INVALID_STATE && !a);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,false)==ESP_OK);
    const char *bad[] = {"", "/", "/file", "dir/", "dir//file", ".", "..", "./file",
                        "dir/../file", "dir/./file", "dir\\file", "C:file", "name.", "name ",
                        " x", "dir /file", "dir./file", "file\nname", "a*","a?","a|","a<","a>","a\""};
    for (size_t i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        a=99;
        assert(eg_fs_open(&s, 1,1,bad[i],EG_FS_OPEN_READ,&a)==ESP_ERR_INVALID_ARG && !a);
        assert(eg_fs_remove(&s,1,bad[i])==ESP_ERR_INVALID_ARG);
    }
    char path[EG_FS_PATH_MAX+2];
    memset(path,'a',sizeof(path));
    path[sizeof(path)-1]=0;
    assert(eg_fs_open(&s, 1,1,path,EG_FS_OPEN_READ,&a)==ESP_ERR_INVALID_ARG);
    path[EG_FS_PATH_MAX]=0;
    assert(eg_fs_open(&s, 1,1,"file",0,&a)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ|EG_FS_OPEN_CREATE,&a)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_WRITE|EG_FS_OPEN_EXCLUSIVE,&a)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_WRITE|EG_FS_OPEN_TRUNCATE|EG_FS_OPEN_APPEND,&a)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_open(&s, 1,1,"file",128,&a)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_open(&s, 1,99,"file",EG_FS_OPEN_READ,&a)==ESP_ERR_NOT_FOUND);
    assert(eg_fs_open(&s, 1,2,"file",EG_FS_OPEN_WRITE,&a)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_fs_mkdir(&s,2,"dir")==ESP_ERR_NOT_SUPPORTED);
    assert(eg_fs_remove(&s,2,"file")==ESP_ERR_NOT_SUPPORTED);
    assert(eg_fs_rename(&s,2,"file","new")==ESP_ERR_NOT_SUPPORTED);
    assert(!f[0].calls && !f[1].calls);
    assert(eg_fs_open(&s, 1,1,path,EG_FS_OPEN_READ,&a)==ESP_OK);
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_WRITE|EG_FS_OPEN_CREATE|EG_FS_OPEN_EXCLUSIVE,&b)==ESP_OK);
    assert(eg_fs_dir_open(&s, 1,2,"",&c)==ESP_OK);
    assert(eg_fs_open(&s, 1,2,"file",EG_FS_OPEN_READ,&d)==ESP_OK);
    assert(eg_fs_dir_open(&s, 1,1,"",&tmp)==ESP_ERR_NO_MEM && !tmp);
    assert(eg_storage_unmount(&s,1)==ESP_ERR_INVALID_STATE);
    assert(eg_storage_unmount(&s,2)==ESP_ERR_INVALID_STATE);
    assert(!f[0].unmounts && !f[1].unmounts);
    assert(eg_fs_rename(&s,1,"file","new")==ESP_ERR_INVALID_STATE);
    assert(eg_fs_remove(&s,1,"file")==ESP_ERR_INVALID_STATE);
    assert(eg_fs_mkdir(&s,1,"dir")==ESP_OK);

    char data[8]={0}; size_t count=123;
    assert(eg_fs_read(&s, 1,a,data,sizeof(data),&count)==ESP_OK && count==4 && data[0]=='x');
    assert(eg_fs_write(&s, 1,b,data,sizeof(data),&count)==ESP_OK && count==4);
    assert(eg_fs_read(&s, 1,b,data,sizeof(data),&count)==ESP_ERR_NOT_SUPPORTED && !count);
    assert(eg_fs_write(&s, 1,a,data,sizeof(data),&count)==ESP_ERR_NOT_SUPPORTED && !count);
    assert(eg_fs_read(&s, 1,c,data,sizeof(data),&count)==ESP_ERR_INVALID_STATE && !count);
    unsigned calls=f[0].calls;
    assert(eg_fs_read(&s, 1,a,NULL,0,&count)==ESP_OK && !count && f[0].calls==calls);
    assert(eg_fs_read(&s, 1,a,data,EG_FS_IO_MAX+1,&count)==ESP_ERR_INVALID_ARG && !count);
    assert(eg_fs_read(&s, 1,a,NULL,1,&count)==ESP_ERR_INVALID_ARG);
    f[0].transfer_error=ESP_FAIL;
    assert(eg_fs_read(&s, 1,a,data,sizeof(data),&count)==ESP_FAIL && count==4);
    assert(eg_fs_write(&s, 1,b,data,sizeof(data),&count)==ESP_FAIL && count==4);
    f[0].bad_count=true;
    assert(eg_fs_read(&s, 1,a,data,sizeof(data),&count)==ESP_ERR_INVALID_STATE && !count);
    f[0].bad_count=false;
    f[0].transfer_error=ESP_OK;
    uint64_t pos;
    assert(eg_fs_seek(&s, 1,a,INT64_C(4294967296),EG_FS_SEEK_SET,&pos)==ESP_OK && pos==UINT64_C(4294967296));
    assert(eg_fs_seek(&s, 1,a,-1,EG_FS_SEEK_SET,&pos)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_seek(&s, 1,a,1,(eg_fs_whence_t)3,&pos)==ESP_ERR_INVALID_ARG);
    eg_fs_dirent_t entry; bool end;
    assert(eg_fs_dir_next(&s, 1,a,&entry,&end)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_dir_next(&s, 1,c,&entry,&end)==ESP_OK && !end && entry.info.size==42 &&
           !strcmp(entry.name,"example.txt"));
    assert(eg_fs_dir_next(&s, 1,c,&entry,&end)==ESP_OK && end && !entry.name[0]);
    f[1].bad_dir=true;
    assert(eg_fs_dir_next(&s, 1,c,&entry,&end)==ESP_ERR_INVALID_STATE && !end && !entry.name[0]);
    f[1].bad_dir=false;
    eg_fs_info_t info;
    assert(eg_fs_stat(&s,2,"",&info)==ESP_OK && info.kind==EG_FS_DIRECTORY);
    assert(eg_fs_stat(&s,1,"dir/file",&info)==ESP_OK && info.kind==EG_FS_FILE);
    assert(eg_fs_close(&s, 1,a)==ESP_OK);
    assert(eg_fs_open(&s, 1,1,"other",EG_FS_OPEN_READ,&tmp)==ESP_OK && tmp!=a);
    assert(eg_fs_close(&s, 1,a)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_close(&s, 1,tmp)==ESP_OK && eg_fs_close(&s, 1,b)==ESP_OK);
    assert(eg_fs_rename(&s,1,"file","new")==ESP_OK && eg_fs_remove(&s,1,"new")==ESP_OK);
    assert(eg_storage_unmount(&s,1)==ESP_OK && (caps.ready&EG_CAP_STORAGE));
    assert(eg_storage_mount(&s,1,true)==ESP_OK);
    assert(eg_fs_close(&s, 1,b)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&a)==ESP_OK);
    close_count=0;
    assert(eg_storage_shutdown(&s)==ESP_OK);
    assert(close_count==3 && close_order[0]==104 && close_order[1]==202 && close_order[2]==201);
    assert(!f[0].held && !f[1].held && !caps.ready);
    assert(eg_fs_close(&s, 1,d)==ESP_ERR_INVALID_STATE);
}

static void failed_cleanup(void)
{
    eg_storage_t s={0}; eg_capabilities_t caps;
    fake_t f[2]; eg_storage_provider_t p[2]; setup(&s,&caps,f,p);
    assert(eg_storage_init(&s,p,2,&caps, NULL)==ESP_OK);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,true)==ESP_OK);
    eg_fs_handle_t h1,h2;
    f[0].open_error=ESP_FAIL;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&h1)==ESP_FAIL && !h1 && !f[0].closes);
    f[0].partial_open=true;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&h1)==ESP_FAIL && !h1 && f[0].closes==1);
    assert(!f[0].held && eg_storage_status(&s,1)->state==EG_VOLUME_MOUNTED);
    f[0].open_error=ESP_OK;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&h1)==ESP_OK);
    assert(eg_fs_dir_open(&s, 1,2,"",&h2)==ESP_OK);
    f[0].close_error=ESP_FAIL;
    assert(eg_fs_close(&s, 1,h1)==ESP_FAIL);
    assert(eg_storage_status(&s,1)->state==EG_VOLUME_QUARANTINED);
    assert(eg_fs_close(&s, 1,h1)==ESP_ERR_INVALID_STATE && f[0].closes==2);
    assert(eg_storage_unmount(&s,1)==ESP_FAIL && !f[0].unmounts);
    assert(caps.ready&EG_CAP_STORAGE);
    assert(eg_storage_shutdown(&s)==ESP_FAIL);
    assert(f[1].closes==1 && f[1].unmounts==1 && !f[0].unmounts && !caps.ready);
    assert(eg_storage_shutdown(&s)==ESP_FAIL && f[0].closes==2);
}

static void open_failure_and_exhaustion(void)
{
    eg_storage_t s={0}; eg_capabilities_t caps;
    fake_t f[2]; eg_storage_provider_t p[2]; setup(&s,&caps,f,p);
    /* A declared writable provider must have all mutation callbacks. */
    eg_fs_ops_t incomplete=fs; incomplete.write=NULL;
    p[0].filesystem=&incomplete;
    assert(eg_storage_init(&s,p,2,&caps, NULL)==ESP_ERR_INVALID_ARG);
    p[0].filesystem=&fs;
    p[1].capabilities=EG_STORAGE_READ;
    p[1].filesystem=&incomplete;
    assert(eg_storage_init(&s,p,2,&caps, NULL)==ESP_OK);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,false)==ESP_OK);
    eg_fs_handle_t h;
    f[0].open_error=ESP_FAIL; f[0].partial_open=true; f[0].close_error=ESP_ERR_INVALID_STATE;
    assert(eg_fs_dir_open(&s, 1,1,"",&h)==ESP_FAIL && !h);
    const eg_volume_status_t *v=eg_storage_status(&s,1);
    assert(v->state==EG_VOLUME_QUARANTINED && v->error==ESP_FAIL && v->cleanup_error==ESP_ERR_INVALID_STATE);
    assert(f[0].closes==1 && !f[0].unmounts);
    s.last_token=UINT32_MAX-1; /* Simulate exhaustion without billions of opens. */
    assert(eg_fs_open(&s, 1,2,"file",EG_FS_OPEN_READ,&h)==ESP_OK && h==UINT32_MAX);
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    assert(eg_fs_open(&s, 1,2,"file",EG_FS_OPEN_READ,&h)==ESP_ERR_NO_MEM && !h);
    assert(eg_storage_shutdown(&s)==ESP_ERR_INVALID_STATE && f[1].unmounts==1);
}

static void invalid_native_and_shutdown_close(void)
{
    eg_storage_t s={0}; eg_capabilities_t caps;
    fake_t f[2]; eg_storage_provider_t p[2]; setup(&s,&caps,f,p);
    assert(eg_storage_init(&s,p,2,&caps, NULL)==ESP_OK);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,true)==ESP_OK);
    eg_fs_handle_t h;
    f[0].zero_success=true;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&h)==ESP_ERR_INVALID_STATE && !h);
    assert(eg_storage_status(&s,1)->state==EG_VOLUME_QUARANTINED && !f[0].closes);
    assert(eg_fs_dir_open(&s, 1,2,"",&h)==ESP_OK);
    f[1].close_error=ESP_FAIL;
    assert(eg_storage_shutdown(&s)==ESP_ERR_INVALID_STATE);
    assert(eg_storage_status(&s,2)->state==EG_VOLUME_QUARANTINED);
    assert(!f[0].unmounts && !f[1].unmounts && !caps.ready && f[1].closes==1);
}

static void independent_shutdown(void)
{
    eg_storage_t s={0}; eg_capabilities_t caps;
    fake_t f[2]; eg_storage_provider_t p[2]; setup(&s,&caps,f,p);
    assert(eg_storage_init(&s,p,2,&caps, NULL)==ESP_OK);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,true)==ESP_OK);
    eg_fs_handle_t h;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&h)==ESP_OK);
    assert(eg_fs_open(&s, 1,2,"file",EG_FS_OPEN_READ,&h)==ESP_OK);
    assert(eg_fs_dir_open(&s, 1,2,"",&h)==ESP_OK);
    f[1].close_error=ESP_FAIL;
    assert(eg_storage_shutdown(&s)==ESP_FAIL);
    assert(close_count==2 && close_order[0]==202 && close_order[1]==101);
    assert(eg_storage_status(&s,2)->state==EG_VOLUME_QUARANTINED && f[1].held);
    assert(!f[1].unmounts && f[1].closes==1);
    assert(eg_storage_status(&s,1)->state==EG_VOLUME_UNMOUNTED && !f[0].held && f[0].unmounts==1);
    assert(!caps.ready);
}

static void mount_only(void)
{
    eg_storage_t s={0}; eg_capabilities_t caps;
    fake_t f[2]; eg_storage_provider_t p[2]; setup(&s,&caps,f,p);
    p[0].filesystem=NULL;
    assert(eg_storage_init(&s,p,1,&caps, NULL)==ESP_OK);
    assert(eg_storage_mount(&s,1,false)==ESP_OK);
    eg_fs_handle_t h;
    assert(eg_fs_open(&s, 1,1,"file",EG_FS_OPEN_READ,&h)==ESP_ERR_NOT_SUPPORTED && !h);
    assert(eg_storage_shutdown(&s)==ESP_OK);
}

static void owner_isolation(void)
{
    eg_storage_t s={0}; eg_capabilities_t caps;
    fake_t f[2]; eg_storage_provider_t p[2]; setup(&s,&caps,f,p);
    eg_event_bus_t events;
    eg_events_init(&events);
    assert(eg_storage_init(&s,p,2,&caps,&events)==ESP_OK);
    assert(eg_storage_mount(&s,1,true)==ESP_OK && eg_storage_mount(&s,2,true)==ESP_OK);
    assert(eg_events_dispatch(&events,8)==2);
    eg_fs_handle_t a,b,c,d,none;
    assert(eg_fs_open(&s,EG_STORAGE_NO_OWNER,1,"file",EG_FS_OPEN_READ,&none)==ESP_ERR_INVALID_ARG && !none);
    assert(eg_fs_open(&s,3,1,"a",EG_FS_OPEN_READ|EG_FS_OPEN_WRITE,&a)==ESP_OK);
    assert(eg_fs_dir_open(&s,4,1,"",&b)==ESP_OK);
    assert(eg_fs_dir_open(&s,3,2,"",&c)==ESP_OK);
    assert(eg_fs_open(&s,4,2,"b",EG_FS_OPEN_READ,&d)==ESP_OK);
    unsigned calls=f[0].calls+f[1].calls;
    char data[8]; size_t n; uint64_t pos; eg_fs_dirent_t entry; bool end;
    assert(eg_fs_read(&s,4,a,data,sizeof(data),&n)==ESP_ERR_INVALID_STATE && !n);
    assert(eg_fs_write(&s,4,a,data,sizeof(data),&n)==ESP_ERR_INVALID_STATE && !n);
    assert(eg_fs_seek(&s,4,a,0,EG_FS_SEEK_SET,&pos)==ESP_ERR_INVALID_STATE && !pos);
    assert(eg_fs_dir_next(&s,4,c,&entry,&end)==ESP_ERR_INVALID_STATE && !end);
    assert(eg_fs_close(&s,4,a)==ESP_ERR_INVALID_STATE);
    assert(f[0].calls+f[1].calls==calls);
    eg_storage_volume_info_t info;
    assert(eg_storage_volume_info(&s,0,&info)==ESP_OK && info.handles==2);
    assert(eg_storage_volume_info(&s,1,&info)==ESP_OK && info.handles==2);
    assert(eg_fs_close_owner(&s,EG_STORAGE_NO_OWNER)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_close_owner(&s,99)==ESP_OK && !close_count);
    assert(eg_fs_close_owner(&s,3)==ESP_OK && close_count==2 &&
           close_order[0]==201 && close_order[1]==101);
    assert(eg_fs_close(&s,3,a)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_close_owner(&s,3)==ESP_OK && close_count==2);
    assert(eg_storage_volume_info(&s,0,&info)==ESP_OK && info.handles==1);
    assert(eg_storage_volume_info(&s,1,&info)==ESP_OK && info.handles==1);
    assert(eg_fs_dir_next(&s,4,b,&entry,&end)==ESP_OK && !end);
    assert(eg_fs_read(&s,4,d,data,sizeof(data),&n)==ESP_OK && n==4);
    assert(eg_fs_open(&s,3,1,"a",EG_FS_OPEN_READ,&a)==ESP_OK);
    assert(eg_fs_open(&s,3,2,"b",EG_FS_OPEN_READ,&c)==ESP_OK);
    f[1].close_error=ESP_FAIL;
    assert(eg_fs_close_owner(&s,3)==ESP_FAIL && close_count==4 &&
           close_order[2]==203 && close_order[3]==103);
    assert(eg_storage_volume_info(&s,1,&info)==ESP_OK && info.handles==2 &&
           info.status.state==EG_VOLUME_QUARANTINED && info.status.cleanup_error==ESP_FAIL);
    assert(events.count==1 && events.queue[events.head].type==EG_EVENT_STORAGE_VOLUME &&
           events.queue[events.head].source==2 && events.queue[events.head].detail==EG_VOLUME_QUARANTINED);
    assert(eg_fs_close_owner(&s,3)==ESP_FAIL && close_count==4);
    assert(eg_fs_close_owner(&s,4)==ESP_FAIL && close_count==5 && close_order[4]==102);
    assert(eg_storage_unmount(&s,1)==ESP_OK && !caps.ready);
    assert(eg_storage_shutdown(&s)==ESP_FAIL && !f[1].unmounts && f[1].closes==2);
}

int main(void)
{
    owner_isolation();
    paths_modes_and_handles();
    failed_cleanup();
    open_failure_and_exhaustion();
    invalid_native_and_shutdown_close();
    independent_shutdown();
    mount_only();
    printf("Filesystem bounds, stale handles, streaming metadata and quarantine tests passed\n");
    return 0;
}
