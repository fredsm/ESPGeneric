/* Host adapter simulation. Real host, DMA and media require physical tests. */
#include "eg_storage_sdmmc.h"
#include "eg_fs.h"
#include "eg_board.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "flash_sdk.h"
#include <assert.h>
#include <string.h>

static eg_board_info_t board = {.schema_version=2, .routing_verified=true, .target="esp32s3"};
static eg_board_interface_t interface = {
    .id="sd-bus", .kind=EG_BOARD_SDMMC, .instance=1, .rate=20000000,
    .pins.sdmmc={.clk=3,.cmd=4,.d0=5,.d1=6,.d2=7,.d3=8}
};
static eg_board_device_t device = {
    .id="sd-slot", .driver="storage-sdmmc", .kind=EG_BOARD_SDMMC, .interface_index=0
};
const eg_board_info_t *eg_board_info(void) { return &board; }
esp_err_t eg_board_init(void) { return ESP_OK; }
const eg_board_interface_t *eg_board_interfaces(size_t *count) { *count=1; return &interface; }
const eg_board_device_t *eg_board_devices(size_t *count) { *count=1; return &device; }
uint16_t eg_board_controller_mask(eg_board_kind_t kind)
{ return kind==EG_BOARD_SDMMC ? (uint16_t)(1u<<interface.instance) : 0; }
bool eg_board_gpio_assignable(unsigned n) { return n>=1 && n<=48; }
bool eg_board_gpio_output_assignable(unsigned n) { return eg_board_gpio_assignable(n); }

static const ff_diskio_impl_t *disk;
static bool host_on, slot, mounted, fail_init, fail_slot, missing, blank, fail_read, fail_stop;
static unsigned starts, writes, resets, stops, bus_width=4;
static BYTE media[512];
#ifdef EG_SDMMC_SHARED
#include "eg_sdmmc_shared.h"
static bool peer, corrupt_count;
void peer_setup(void);
int peer_start(bool fail_wifi);
int peer_stop(bool global,bool fail);
void peer_check(void);
void peer_fault(void);
void peer_blocked(void);
void traffic_start(void);
void traffic_stop(void);
void check_guards(void);
int transfer(int slot_id);
esp_err_t sdmmc_host_do_transaction(int id,sdmmc_command_t *cmd)
{
    assert(cmd && host_on && (id==1 ? peer : slot));
    return ESP_OK;
}
#else
enum { peer=0, corrupt_count=0 };
#endif
#ifdef EG_SDMMC_LDO4
#include "esp_ldo_regulator.h"
#include "freertos/task.h"
static struct ldo_stub { bool on; } rail;
static bool fail_power, fail_release, settled;
esp_err_t esp_ldo_acquire_channel(const esp_ldo_channel_config_t *c,esp_ldo_channel_handle_t *h)
{
    assert(!rail.on && host_on==peer && c->chan_id==4 && c->voltage_mv==3300);
    if(fail_power)return ESP_FAIL;
    rail.on=true; *h=&rail; return ESP_OK;
}
void vTaskDelay(TickType_t ticks){assert(rail.on && ticks && host_on==peer); settled=true;}
esp_err_t esp_ldo_release_channel(esp_ldo_channel_handle_t h)
{
    assert(h==&rail && rail.on && host_on==peer && !slot && !mounted);
    if(fail_release)return ESP_FAIL;
    rail.on=settled=false; return ESP_OK;
}
#endif

static void drive(const char *p) { assert(p[0]=='0' && p[1]==':'); }
esp_err_t sdmmc_host_get_state(sdmmc_host_state_t *s)
{ s->host_initialized=host_on; s->num_of_init_slots=slot+peer+corrupt_count; return ESP_OK; }
esp_err_t sdmmc_host_init(void)
{
#ifdef EG_SDMMC_SHARED
    if(host_on)return ESP_OK;
#else
    assert(!host_on);
#endif
    ++starts;
#ifdef EG_SDMMC_LDO4
#ifndef EG_SDMMC_SHARED
    assert(rail.on && settled);
#endif
#endif
    if (fail_init) return ESP_FAIL;
    host_on=true;
    return ESP_OK;
}
esp_err_t sdmmc_host_init_slot(int id,const sdmmc_slot_config_t *c)
{
#ifdef EG_SDMMC_SHARED
    if(id==1){
        assert(host_on && !peer && c->width==4);
        if(fail_slot)return ESP_FAIL;
        peer=true; return ESP_OK;
    }
    assert(rail.on && settled);
#endif
    assert(host_on && !slot && id==interface.instance && c->width==bus_width);
    assert(c->clk==interface.pins.sdmmc.clk && c->cmd==interface.pins.sdmmc.cmd && c->d0==interface.pins.sdmmc.d0);
    if (bus_width==4) {
        assert(c->d1==interface.pins.sdmmc.d1 && c->d2==interface.pins.sdmmc.d2 && c->d3==interface.pins.sdmmc.d3);
    } else assert(c->d1==-1 && c->d2==-1 && c->d3==-1);
    assert(c->d4==-1 && c->d5==-1 && c->d6==-1 && c->d7==-1);
    assert(c->cd==-1 && c->wp==-1 && c->flags==0);
    if (fail_slot) return ESP_FAIL;
    slot=true;
    return ESP_OK;
}
esp_err_t sdmmc_host_deinit_slot(int id)
{
#ifdef EG_SDMMC_SHARED
    if(id==1){assert(peer); peer=false; host_on=slot; return fail_stop ? ESP_FAIL : ESP_OK;}
    assert(slot);
#endif
    assert(id==interface.instance && host_on && !disk && !mounted);
    ++stops;
    if (fail_stop) return ESP_FAIL;
    slot=false; host_on=peer;
    return ESP_OK;
}
esp_err_t gpio_reset_pin(gpio_num_t pin)
{ assert(host_on==peer && eg_board_gpio_assignable(pin)); ++resets; return ESP_OK; }
esp_err_t sdmmc_host_get_real_freq(int id,int *khz)
{ assert(host_on && slot && id==interface.instance); *khz=20000; return ESP_OK; }
esp_err_t sdmmc_card_init(const sdmmc_host_t *h,sdmmc_card_t *c)
{
#ifdef EG_SDMMC_SHARED
    assert(!transfer(0)); /* nested command under the negotiation lock */
#endif
    assert(host_on && slot && h->slot==interface.instance && h->max_freq_khz==20000);
    assert(h->flags==(SDMMC_HOST_FLAG_1BIT|SDMMC_HOST_FLAG_DEINIT_ARG|
                     (bus_width==4?SDMMC_HOST_FLAG_4BIT:0)));
    if (missing) return ESP_ERR_NOT_FOUND;
    c->is_mem=true; c->csd.capacity=1024; c->csd.sector_size=512; return ESP_OK;
}
esp_err_t sdmmc_get_status(sdmmc_card_t *c) { assert(slot && c->is_mem); return ESP_OK; }
esp_err_t sdmmc_read_sectors(sdmmc_card_t *c,void *b,size_t start,size_t count)
{
    assert(c->is_mem && slot && start==0 && count==1);
#ifdef EG_SDMMC_SHARED
    assert(!transfer(0));
#endif
    if (fail_read) return ESP_FAIL;
    memcpy(b,media,512); return ESP_OK;
}
esp_err_t sdmmc_write_sectors(sdmmc_card_t *c,const void *b,size_t start,size_t count)
{
    assert(c->is_mem && slot && start==0 && count==1);
#ifdef EG_SDMMC_SHARED
    assert(!transfer(0));
#endif
    ++writes; memcpy(media,b,512); return ESP_OK;
}
esp_err_t ff_diskio_get_drive(BYTE *d) { assert(!disk); *d=0; return ESP_OK; }
void ff_diskio_register(BYTE d,const ff_diskio_impl_t *ops)
{ assert(d==0 && slot && !disk && ops); disk=ops; }
void ff_diskio_unregister(BYTE d) { assert(d==0 && disk && !mounted); disk=NULL; }
FRESULT f_mount(FATFS *fs,const char *d,BYTE opt)
{
    drive(d); assert(disk);
    if (!fs) { assert(mounted && !opt); mounted=false; return FR_OK; }
    assert(!mounted && opt==1);
    mounted=true;
    assert(!(disk->init(0)&STA_NOINIT));
    return blank ? FR_NO_FILESYSTEM : FR_OK;
}
FRESULT f_mkfs(const char *d,const MKFS_PARM *p,void *work,UINT n)
{ (void)d; (void)p; (void)work; (void)n; assert(0 && "removable media must never format"); return FR_INT_ERR; }
FRESULT f_open(FIL *f,const char *p,BYTE m) { drive(p); assert(mounted); f->mode=m; f->size=512; return FR_OK; }
FRESULT f_close(FIL *f) { (void)f; return FR_OK; }
FRESULT f_read(FIL *f,void *b,UINT n,UINT *done)
{ (void)f; assert(n==512); if (disk->read(0,b,0,1)!=RES_OK) return FR_DISK_ERR; *done=n; return FR_OK; }
FRESULT f_write(FIL *f,const void *b,UINT n,UINT *done)
{ (void)f; assert(n==512); if (disk->write(0,b,0,1)!=RES_OK) return FR_DISK_ERR; *done=n; return FR_OK; }
FRESULT f_lseek(FIL *f,FSIZE_t p) { f->pos=p; return FR_OK; }
FRESULT f_truncate(FIL *f) { f->size=f->pos; return FR_OK; }
FRESULT f_opendir(FF_DIR *d,const char *p) { (void)d; drive(p); return FR_OK; }
FRESULT f_closedir(FF_DIR *d) { (void)d; return FR_OK; }
FRESULT f_readdir(FF_DIR *d,FILINFO *i) { (void)d; memset(i,0,sizeof(*i)); return FR_OK; }
FRESULT f_stat(const char *p,FILINFO *i) { drive(p); memset(i,0,sizeof(*i)); return FR_OK; }
FRESULT f_mkdir(const char *p) { drive(p); return FR_OK; }
FRESULT f_unlink(const char *p) { drive(p); return FR_OK; }
FRESULT f_rename(const char *a,const char *b) { drive(a); drive(b); return FR_OK; }

#ifdef EG_SDMMC_SHARED
#include "sdmmc_coexist.inc"
#endif

int main(int argc,char **argv)
{
    assert(argc==2);
    bool p4=!strcmp(argv[1],"p4");
#ifdef EG_SDMMC_LDO4
    p4=true;
#endif
    bool fail_host=!strcmp(argv[1],"init-fail");
    if (p4) {
        board.target="esp32p4"; interface.instance=0; bus_width=1;
        interface.pins.sdmmc.clk=43; interface.pins.sdmmc.cmd=44; interface.pins.sdmmc.d0=39;
        interface.pins.sdmmc.d1=interface.pins.sdmmc.d2=interface.pins.sdmmc.d3=EG_BOARD_NO_PIN;
    }
    eg_resources_t resources;
    eg_resource_policy_t policy = {
        .gpio=(UINT64_C(1)<<49)-2,
        .controllers={[EG_RESOURCE_SDMMC-1]=(uint16_t)(1u<<interface.instance)}
    };
#ifdef EG_SDMMC_LDO4
    policy.controllers[EG_RESOURCE_LDO-1]=1u<<4;
#endif
    eg_resources_init(&resources,&policy);
#ifdef EG_SDMMC_SHARED
    bus_width=4;
    interface.pins.sdmmc.d1=40; interface.pins.sdmmc.d2=41; interface.pins.sdmmc.d3=42;
    assert(!eg_sdmmc_bind(&resources,7,8));
    resources.policy.controllers[EG_RESOURCE_SDMMC-1]=3;
    assert(eg_sdmmc_bind(&resources,7,8));
    assert(!eg_storage_sdmmc_provider(&resources,8));
#endif
    board.routing_verified=false;
    assert(!eg_storage_sdmmc_provider(&resources,7));
    board.routing_verified=true;
    device.driver="spi";
    assert(!eg_storage_sdmmc_provider(&resources,7));
    device.driver="storage-sdmmc";
    uint8_t saved=interface.pins.sdmmc.clk;
    interface.pins.sdmmc.clk=interface.pins.sdmmc.cmd;
    assert(!eg_storage_sdmmc_provider(&resources,7));
    interface.pins.sdmmc.clk=saved;
    if (p4) {
        interface.pins.sdmmc.clk=45;
        assert(!eg_storage_sdmmc_provider(&resources,7));
        interface.pins.sdmmc.clk=saved;
    }
    const eg_storage_provider_t *p=eg_storage_sdmmc_provider(&resources,7);
    assert(p && p->id==EG_STORAGE_SDMMC_VOLUME && (p->capabilities&EG_STORAGE_REMOVABLE));
    eg_storage_t s={0};
    eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_STORAGE));
    assert(eg_storage_init(&s,p,1,&caps, NULL)==ESP_OK && !resources.count && !starts);
    uint8_t id=p->id;
#ifdef EG_SDMMC_SHARED
    return coexist(argv[1],&resources,&s,id);
#endif
    unsigned claims=bus_width+3;
#ifdef EG_SDMMC_LDO4
    ++claims;
    const eg_resource_key_t ldo={EG_RESOURCE_LDO,4};
    assert(eg_resources_claim(&resources,3,&ldo,1));
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !rail.on && !starts);
    assert(eg_resources_release(&resources,3,&ldo,1));
    fail_power=true;
    assert(eg_storage_mount(&s,id,true)==ESP_FAIL && !resources.count && !rail.on && !starts);
    fail_power=false;
    if(!strcmp(argv[1],"ldo-stop")){
        assert(!eg_storage_mount(&s,id,false) && rail.on);
        fail_release=true;
        assert(eg_storage_unmount(&s,id)==ESP_FAIL && rail.on && resources.count==claims);
        assert(eg_storage_status(&s,id)->state==EG_VOLUME_QUARANTINED);
        return 0;
    }
#endif
    const eg_resource_key_t controller={EG_RESOURCE_SDMMC,interface.instance};
    const eg_resource_key_t gpio={EG_RESOURCE_GPIO,saved};
    assert(eg_storage_format(&s,id,true)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_resources_claim(&resources,7,&controller,1));
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !starts && resources.count==1);
    assert(eg_resources_release(&resources,7,&controller,1));
    assert(eg_resources_claim(&resources,3,&gpio,1));
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !starts && resources.count==1);
    assert(eg_resources_release(&resources,3,&gpio,1));
    host_on=slot=true;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !starts && !stops && !resources.count && host_on);
    host_on=slot=false;
    if (fail_host) {
        fail_init=true;
        assert(eg_storage_mount(&s,id,true)==ESP_FAIL && resources.count==claims && !stops);
        assert(eg_storage_status(&s,id)->state==EG_VOLUME_QUARANTINED);
        assert(eg_storage_shutdown(&s)==ESP_ERR_INVALID_STATE);
        return 0;
    }
    fail_slot=true;
    assert(eg_storage_mount(&s,id,true)==ESP_FAIL && !resources.count && !host_on && stops==1);
    assert(resets==(bus_width+2));
    fail_slot=false; missing=true;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_NOT_FOUND && !resources.count && !slot);
    missing=false; blank=true;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_NOT_FOUND && !resources.count && !disk);
    blank=false;
    assert(eg_storage_mount(&s,id,true)==ESP_OK && resources.count==claims && caps.ready);
    assert(!eg_resources_claim(&resources,3,&controller,1));
    eg_fs_handle_t h;
    BYTE data[512]; memset(data,0xa5,sizeof(data));
    size_t n;
    assert(disk->read(0,data,1024,1)==RES_PARERR);
    assert(disk->read(0,data,0,9)==RES_PARERR);
    assert(eg_fs_open(&s, 1,id,"data",EG_FS_OPEN_WRITE,&h)==ESP_OK);
    assert(eg_fs_write(&s, 1,h,data,sizeof(data),&n)==ESP_OK && n==512 && writes==1);
    assert(eg_storage_unmount(&s,id)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    assert(eg_storage_unmount(&s,id)==ESP_OK && !resources.count && !disk && !caps.ready);
    assert(eg_storage_mount(&s,id,false)==ESP_OK && disk->status(0)==STA_PROTECT);
    assert(disk->write(0,data,0,1)==RES_WRPRT && writes==1);
    assert(eg_fs_open(&s, 1,id,"data",EG_FS_OPEN_WRITE,&h)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_fs_open(&s, 1,id,"data",EG_FS_OPEN_READ,&h)==ESP_OK);
    memset(data,0,sizeof(data));
    assert(eg_fs_read(&s, 1,h,data,sizeof(data),&n)==ESP_OK && n==512 && data[0]==0xa5);
    fail_read=true;
    assert(eg_fs_read(&s, 1,h,data,sizeof(data),&n)==ESP_FAIL && !n);
    fail_read=false;
    assert(eg_fs_read(&s, 1,h,data,sizeof(data),&n)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    assert(eg_storage_unmount(&s,id)==ESP_OK && !resources.count);
    assert(eg_storage_mount(&s,id,true)==ESP_OK);
    fail_stop=true;
    assert(eg_storage_unmount(&s,id)==ESP_FAIL && resources.count==claims && host_on && !disk);
    assert(eg_storage_status(&s,id)->state==EG_VOLUME_QUARANTINED && !caps.ready);
    assert(eg_storage_shutdown(&s)==ESP_FAIL);
    return 0;
}
