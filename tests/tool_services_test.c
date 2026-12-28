#include <assert.h>
#include "eg_power.h"
#include "eg_connectivity.h"
#include "eg_fs.h"
#include "eg_tool_services.h"

static eg_tools_t tools;
static eg_power_t power;
static eg_connectivity_t conn;
static eg_storage_t storage;
static eg_resources_t resources;
static eg_capabilities_t caps;
static unsigned connects, disconnects, opened, closed, unmounts;
static bool close_fails;
uint64_t eg_system_uptime_us(void){return 1000;}
static esp_err_t conn_start(void *ctx,uint32_t gen){(void)ctx;(void)gen;++connects;return ESP_OK;}
static esp_err_t conn_stop(void *ctx){(void)ctx;++disconnects;return ESP_OK;}
static esp_err_t mount(void *ctx,bool writable){(void)ctx;(void)writable;return ESP_OK;}
static esp_err_t unmount(void *ctx){(void)ctx;++unmounts;return ESP_OK;}
static esp_err_t open_file(void *c,const char *p,uint8_t mode,uintptr_t *h)
{(void)c;(void)p;(void)mode;*h=++opened;return ESP_OK;}
static esp_err_t close_file(void *c,uintptr_t h)
{(void)c;assert(h);if(close_fails)return ESP_FAIL;++closed;return ESP_OK;}
static esp_err_t read_file(void *c,uintptr_t h,void *b,size_t n,size_t *done)
{(void)c;(void)h;(void)b;(void)n;*done=0;return ESP_OK;}
static esp_err_t seek_file(void *c,uintptr_t h,int64_t off,eg_fs_whence_t w,uint64_t *p)
{(void)c;(void)h;(void)off;(void)w;*p=0;return ESP_OK;}
static esp_err_t open_dir(void *c,const char *p,uintptr_t *h){return open_file(c,p,0,h);}
static esp_err_t next_dir(void *c,uintptr_t h,eg_fs_dirent_t *d,bool *end)
{(void)c;(void)h;(void)d;*end=true;return ESP_OK;}
static esp_err_t stat_file(void *c,const char *p,eg_fs_info_t *i)
{(void)c;(void)p;*i=(eg_fs_info_t){.kind=EG_FS_FILE};return ESP_OK;}
static const eg_conn_ops_t conn_ops={.start=conn_start,.stop=conn_stop};
static const eg_storage_ops_t storage_ops={mount,unmount};
static const eg_fs_ops_t fs_ops={
    .file_open=open_file,.file_close=close_file,.read=read_file,.seek=seek_file,
    .dir_open=open_dir,.dir_close=close_file,.dir_next=next_dir,.stat=stat_file
};
static const eg_conn_provider_t provider={.ops=&conn_ops,.kind=EG_CONN_STA};
static const eg_storage_provider_t volume={.ops=&storage_ops,.id=0,.kind=EG_STORAGE_FLASH,
    .capabilities=EG_STORAGE_READ,.filesystem=&fs_ops};
static esp_err_t acquire(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *args,size_t count,eg_tool_next_t *next)
{
    (void)args; (void)count;
    (void)ctx;(void)now;(void)next;
    esp_err_t err=eg_power_request(&power,owner,EG_POWER_REQUIRE_ALL);
    if (!err) err=eg_conn_request(&conn,EG_CONN_STA,owner);
    if (!err) {
        eg_fs_handle_t handle;
        err=eg_fs_open(&storage,owner,0,"file",EG_FS_OPEN_READ,&handle);
    }
    return err;
}
static esp_err_t step(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{(void)ctx;(void)owner;(void)now;(void)next;return ESP_OK;}
static esp_err_t stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{(void)ctx;(void)owner;(void)reason;return ESP_OK;}
static const eg_tool_ops_t ops={.start=acquire,.step=step,.stop=stop};
static uint32_t leases(void)
{
    eg_conn_status_t s;assert(!eg_conn_status(&conn,EG_CONN_STA,&s));return s.owners;
}
int main(void)
{
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_TOOLS|EG_CAP_POWER|EG_CAP_STORAGE|EG_CAP_CONNECTIVITY));
    eg_resources_init(&resources,NULL);
    assert(!eg_power_init(&power,&caps,NULL));
    assert(!eg_conn_init(&conn,&provider,1,EG_CONN_BIT(EG_CONN_STA),&caps,NULL));
    assert(!eg_conn_set_mode(&conn,EG_CONN_STA,EG_CONN_AUTO));
    assert(!eg_storage_init(&storage,&volume,1,&caps,NULL));
    assert(!eg_storage_mount(&storage,0,false));
    eg_tool_services_t services={.resources=&resources,.power=&power,.connectivity=&conn,.storage=&storage};
    eg_tool_slot_t background={0};
    const eg_tool_binding_t binding={.admit=eg_tool_services_admit,.retire=eg_tool_services_retire,
        .context=&services,.activity=eg_tool_services_activity,.background=&background,.foreground_owner=16,.background_owner=17};
    const eg_tool_descriptor_t catalog[]={
        {.name="first",.id=1,.required=EG_CAP_POWER|EG_CAP_STORAGE|EG_CAP_CONNECTIVITY,.may_be_inactive=EG_CAP_CONNECTIVITY,.ops=&ops},
        {.name="second",.id=2,.flags=EG_TOOL_BACKGROUND,.ops=&ops}
    };
    assert(eg_tools_init(&tools,catalog,2,&caps));
    assert(!eg_tools_bind(&tools,&binding));
    assert(!eg_power_request(&power,5,EG_POWER_REQUIRE_NO_SLEEP));
    assert(!eg_conn_request(&conn,EG_CONN_STA,5));
    eg_fs_handle_t external;
    assert(!eg_fs_open(&storage,5,0,"other",EG_FS_OPEN_READ,&external));
    assert(!eg_tools_start(&tools,1,false,1000));
    assert(!eg_tools_start(&tools,2,true,1000));
    assert(connects==1 && opened==3 && leases()==0x30020);
    assert(eg_tool_services_admit(&services,16)==ESP_ERR_INVALID_STATE);
    assert(!eg_tools_cancel(&tools,1));
    assert(closed==1 && !eg_fs_owner_has_handles(&storage,16));
    assert(eg_fs_owner_has_handles(&storage,17) && eg_fs_owner_has_handles(&storage,5));
    assert(leases()==0x20020 && power.performance_owners==0x20000 && power.no_sleep_owners==0x20020);
    assert(!disconnects && !unmounts);
    assert(!eg_tools_cancel(&tools,2));
    assert(closed==2 && leases()==0x20 && power.no_sleep_owners==0x20 && !power.performance_owners);
    assert(eg_tools_quiescent(&tools));
    assert(!eg_fs_close(&storage,5,external));
    assert(!eg_conn_release(&conn,EG_CONN_STA,5));
    assert(!eg_power_release(&power,5,EG_POWER_REQUIRE_ALL));
    assert(disconnects==1 && closed==3 && !unmounts);
    assert(!eg_tools_start(&tools,1,false,1000));
    close_fails=true;
    assert(eg_tools_cancel(&tools,1)==ESP_FAIL);
    assert(eg_fs_owner_has_handles(&storage,16) && leases()==0x10000 && power.performance_owners==0x10000);
    assert(eg_storage_status(&storage,0)->state==EG_VOLUME_QUARANTINED);
    assert(!eg_tools_quiescent(&tools) && !eg_tools_shutdown(&tools));
    assert(!unmounts && disconnects==1 && closed==3);
    return 0;
}
