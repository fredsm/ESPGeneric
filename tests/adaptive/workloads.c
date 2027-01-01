#include <string.h>
#include <stdio.h>
#include "eg_storage_fat.h"
#include "eg_persist.h"
#include "eg_workload.h"
#include "esp_heap_caps.h"
static int64_t clock_now;
int64_t eg_test_clock_us(void){return clock_now;}
#define main original_tool_test
#include "../tool_execution_test.c"
#undef main

static bool pressure, media = true;
static unsigned calls, writes, opens, quota_free = 4000, clusters = 4096, max_io;
static FATFS *mounted;
static uint8_t payload[8192];
static int64_t tick, cost;

int64_t esp_timer_get_time(void) { int64_t now=tick; tick+=cost; return now; }
void heap_caps_get_info(multi_heap_info_t *info, uint32_t mask)
{
    (void)mask;
    *info=(multi_heap_info_t){65536,4096,pressure ? 128 : 32768};
}
size_t heap_caps_get_total_size(uint32_t caps) { (void)caps; return 131072; }
FRESULT f_mount(FATFS *fs,const char *name,int mode)
{
    (void)name;(void)mode;
    if (fs && !media) return FR_NOT_READY;
    if (fs) *fs=(FATFS){1,clusters+2};
    mounted=fs;
    return FR_OK;
}
FRESULT f_getfree(const char *path,DWORD *n,FATFS **fs)
{
    (void)path;
    *n=quota_free;
    *fs=mounted;
    return media ? FR_OK : FR_NOT_READY;
}
FRESULT f_open(FIL *f,const char *name,BYTE flags)
{
    (void)name;
    ++opens;
    *f=(FIL){0,flags & FA_CREATE_ALWAYS ? 0 : sizeof(payload)};
    return FR_OK;
}
FRESULT f_close(FIL *f){(void)f;return FR_OK;}
FRESULT f_truncate(FIL *f){f->size=f->pos;return FR_OK;}
FRESULT f_lseek(FIL *f,FSIZE_t off){f->pos=off;return FR_OK;}
FRESULT f_read(FIL *f,void *dst,UINT n,UINT *done)
{
    ++calls;
    if (!media) { *done=0; return FR_DISK_ERR; }
    if (n>max_io) max_io=n;
    if (n>f->size-f->pos) n=f->size-f->pos;
    memcpy(dst,payload+f->pos,n);
    *done=n;
    f->pos+=n;
    return FR_OK;
}
FRESULT f_write(FIL *f,const void *src,UINT n,UINT *done)
{
    ++writes;
    assert(n<=sizeof(payload)-f->pos);
    memcpy(payload+f->pos,src,n);
    *done=n;
    f->pos+=n;
    if(f->size<f->pos)f->size=f->pos;
    return FR_OK;
}
FRESULT f_mkfs(const char *p,const MKFS_PARM *m,void *b,UINT n)
{(void)p;(void)m;(void)b;(void)n;assert(0);return FR_DENIED;}
FRESULT f_opendir(FF_DIR *d,const char *p){(void)d;(void)p;return FR_OK;}
FRESULT f_closedir(FF_DIR *d){(void)d;return FR_OK;}
FRESULT f_readdir(FF_DIR *d,FILINFO *i){(void)d;(void)i;return FR_NO_FILE;}
FRESULT f_stat(const char *p,FILINFO *i){(void)p;(void)i;return FR_NO_FILE;}
FRESULT f_mkdir(const char *p){(void)p;return FR_OK;}
FRESULT f_unlink(const char *p){(void)p;assert(0);return FR_DENIED;}
FRESULT f_rename(const char *p,const char *q){(void)p;(void)q;return FR_OK;}
static esp_err_t mount_volume(void *ctx,bool write){return eg_fat_mount(ctx,write);}
static esp_err_t detach(void *ctx){return eg_fat_detach(ctx);}

static void storage(void)
{
    eg_storage_t s={0};
    eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_STORAGE));
    eg_fat_volume_t volume={.drive=0,.fixed_media=true};
    const eg_storage_ops_t api={mount_volume,detach};
    const eg_storage_provider_t p={.id=1,.kind=EG_STORAGE_FLASH,.ops=&api,.context=&volume,
        .capabilities=EG_STORAGE_READ|EG_STORAGE_WRITE,.filesystem=&eg_fat_fs_ops};
    assert(!eg_storage_init(&s,&p,1,&caps,NULL));
    assert(!eg_storage_mount(&s,1,true));
    unsigned char buf[4096]={1};
    assert(!eg_persist_save(&s,1,1,"item",1,buf,sizeof(buf),true));
    assert(writes==3);
    unsigned before=opens;
    unsigned char original[sizeof(payload)];
    memcpy(original,payload,sizeof(payload));
    quota_free=800; /* over 85% of usable clusters despite raw space */
    assert(eg_persist_save(&s,1,1,"item",1,buf,sizeof(buf),true)==ESP_ERR_NO_MEM);
    quota_free=250;
    assert(eg_fs_mkdir(&s,1,"new")==ESP_ERR_NO_MEM);
    assert(opens==before && !memcmp(original,payload,sizeof(payload)));
    quota_free=4000;
    eg_fs_handle_t h[4];
    for (int i=0;i<3;i++) assert(!eg_fs_open(&s,1,1,"item",EG_FS_OPEN_READ,&h[i]));
    assert(eg_fs_open(&s,1,1,"item",EG_FS_OPEN_READ,&h[3])==ESP_ERR_NO_MEM);
    size_t done;
    uint64_t position;
    assert(!eg_fs_read(&s,1,h[0],buf,4096,&done) && done==4096 && calls==2 && max_io==2048);
    assert(!eg_fs_seek(&s,1,h[0],0,EG_FS_SEEK_SET,&position));
    assert(!eg_fs_read(&s,1,h[0],buf,512,&done) && calls==2 && !memcmp(buf,payload,512));
    uint32_t w[EG_PRESSURE_WORDS];
    eg_work_power(true,0,0);
    assert(eg_work_saving());
    assert(!eg_fs_seek(&s,1,h[0],0,EG_FS_SEEK_SET,&position));
    assert(!eg_fs_read(&s,1,h[0],buf,512,&done)&&calls==2);
    assert(eg_work_page(2,w)&&w[10]==1024&&w[11]==1024&&!w[12]);
    eg_work_power(false,0,0);
    pressure=true;
    max_io=0;
    assert(!eg_fs_read(&s,1,h[0],buf,4096,&done) && done==4096 && max_io==512);
    assert(eg_work_page(2,w)&&!w[10]&&w[12]==1024);
    assert(!eg_fs_close(&s,1,h[2]));
    assert(eg_fs_open(&s,1,1,"item",EG_FS_OPEN_READ,&h[3])==ESP_ERR_NO_MEM);
    pressure=false;
    assert(eg_work_pressure());
    clock_now+=EG_PRESSURE_RECOVERY_MS*INT64_C(1000);
    assert(!eg_work_pressure());
    assert(!eg_fs_close_owner(&s,1) && !eg_storage_unmount(&s,1));
    media=false;
    assert(eg_storage_mount(&s,1,true)!=ESP_OK);
    media=true;
    volume.fixed_media=false;
    clusters=512;quota_free=500;
    for (int i=0;i<32;i++) {
        payload[0]=(unsigned char)i;
        assert(!eg_storage_mount(&s,1,true));
        assert(!eg_fs_open(&s,1,1,"item",EG_FS_OPEN_READ,&h[0]));
        assert(!eg_fs_read(&s,1,h[0],buf,1,&done) && buf[0]==i);
        assert(!eg_fs_seek(&s,1,h[0],0,EG_FS_SEEK_SET,&position));
        media=false;
        assert(eg_fs_read(&s,1,h[0],buf,1,&done)!=ESP_OK && !done);
        media=true;
        assert(!eg_fs_close(&s,1,h[0]) && !eg_storage_unmount(&s,1));
    }
    assert(!eg_storage_shutdown(&s));
}

static unsigned handled, round_no, max_wait;
static void receive(const eg_event_t *event,void *ctx)
{
    assert(event->source==(uint8_t)handled++);
    unsigned wait=round_no-(unsigned)event->value;
    if (wait>max_wait) max_wait=wait;
    assert(!eg_events_dispatch(ctx,8));
}
static void scheduling(void)
{
    eg_event_bus_t bus;
    eg_events_init(&bus);
    assert(eg_events_subscribe(&bus,EG_EVENT_ANY,receive,&bus));
    for (unsigned i=0;i<6;i++) assert(eg_events_post(&bus,(eg_event_t){.type=1,.source=i}));
    assert(!eg_events_post(&bus,(eg_event_t){.type=1}) && bus.dropped==1);
    cost=2100;
    assert(eg_events_dispatch(&bus,8)==1 && bus.time_yields==1);
    cost=1;
    assert(eg_events_dispatch(&bus,8)==1 && bus.batch==2);
    while(bus.count) assert(eg_events_dispatch(&bus,8)>0);
    assert(handled==6 && bus.high_water==6);
    eg_tools_t m={0};
    eg_tool_slot_t background={0};
    eg_capabilities_t caps;
    eg_resources_t resources;
    eg_resources_init(&resources,NULL);
    fake_t f={.m=&m,.immediate=true}, b={.m=&m,.immediate=true};
    const eg_tool_descriptor_t catalog[]={
        {.id=1,.name="front",.ops=&ops,.context=&f},
        {.id=2,.name="back",.flags=EG_TOOL_BACKGROUND,.ops=&ops,.context=&b}
    };
    eg_tool_services_t services={.resources=&resources};
    eg_tool_binding_t binding={.admit=eg_tool_services_admit,.retire=eg_tool_services_retire,
        .context=&services,.background=&background,.foreground_owner=16,.background_owner=17};
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS));
    assert(eg_tools_init(&m,catalog,2,&caps) && !eg_tools_bind(&m,&binding));
    assert(!eg_tools_start(&m,1,false,0));
    pressure=true;
    assert(eg_tools_start(&m,2,true,0)==ESP_ERR_NO_MEM);
    pressure=false;
    assert(eg_work_pressure());
    clock_now+=EG_PRESSURE_RECOVERY_MS*INT64_C(1000);
    assert(!eg_work_pressure());
    assert(!eg_tools_start(&m,2,true,0));
    cost=2100;
    uint32_t w[EG_PRESSURE_WORDS];
    assert(eg_work_page(0,w));
    unsigned entries=w[13], recoveries=w[14];
    for (unsigned i=1;i<=10000;i++) {
        round_no=i;
        if (i%100==1) pressure=true;
        if (i%100==51) {
            pressure=false;
            assert(eg_work_pressure());
            clock_now+=EG_PRESSURE_RECOVERY_MS*INT64_C(1000);
        }
        assert(eg_work_pressure()==pressure);
        if (i%4==1) {
            for (unsigned j=0;j<4;j++)
                assert(eg_events_post(&bus,(eg_event_t){.type=1,.source=(uint8_t)(handled+j),.value=(int32_t)i}));
        }
        assert(eg_events_dispatch(&bus,8)==1);
        assert(eg_work_page(2,w) && w[5]==2 && w[6]==2 && w[7]);
        assert(!eg_tools_pump(&m,i*EG_TOOL_MIN_STEP_US));
        assert(f.steps+b.steps==i && f.steps<=b.steps+1 && b.steps<=f.steps+1);
    }
    assert(f.steps==5000 && b.steps==5000);
    assert(handled==10006 && max_wait==3 && !bus.count && bus.dropped==1);
    assert(eg_work_page(0,w) && w[13]==entries+100 && w[14]==recoveries+100);
    assert(!eg_tools_cancel(&m,1) && !eg_tools_cancel(&m,2));
    assert(eg_work_page(2,w) && !w[5] && !w[7] && !w[10]);
    printf("steps=%u/%u peak=%u events=%u max_wait=%u rounds cache_peak=%u bytes\n",
           f.steps,b.steps,(unsigned)w[6],handled-6,max_wait,(unsigned)w[11]);
}
int main(void)
{
    storage();
    scheduling();
    puts("Adaptive storage and scheduling passed");
    return 0;
}
