/* Simulated SD media & native SDK adapter, not a physical SD card test. */
#include "eg_storage_sdspi.h"
#include "eg_fs.h"
#include "eg_board.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "flash_sdk.h"
#include <assert.h>
#include <string.h>

static eg_board_info_t board = {.schema_version=2, .routing_verified=true};
static const eg_board_interface_t interface = {
    .id="sd-bus", .kind=EG_BOARD_SPI, .instance=SPI2_HOST, .rate=1000000,
    .pins.spi={.sclk=3, .mosi=4, .miso=6}
};
static eg_board_device_t device = {
    .id="sd-slot", .driver="storage-sdspi", .kind=EG_BOARD_SPI, .interface_index=0,
    .config.spi={.clock_hz=1000000, .cs=11, .mode=0}
};
const eg_board_info_t *eg_board_info(void) { return &board; }
esp_err_t eg_board_init(void) { return ESP_OK; }
const eg_board_interface_t *eg_board_interfaces(size_t *count) { *count=1; return &interface; }
const eg_board_device_t *eg_board_devices(size_t *count) { *count=1; return &device; }
uint16_t eg_board_controller_mask(eg_board_kind_t kind) { return kind==EG_BOARD_SPI ? 2 : 0; }
bool eg_board_gpio_assignable(unsigned n) { return n==3 || n==4 || n==6 || n==11; }
bool eg_board_gpio_output_assignable(unsigned n) { return n==3 || n==4 || n==11; }

static const ff_diskio_impl_t *disk;
static bool bus, attached, mounted, fail_bus, fail_attach, missing, blank, fail_read, fail_free, fail_reset;
static unsigned starts, writes, resets;
static BYTE media[512];
static void drive(const char *p) { assert(p[0]=='0' && p[1]==':'); }
esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t *c, spi_dma_chan_t dma)
{
    assert(host==SPI2_HOST && c->mosi_io_num==4 && c->miso_io_num==6 && c->sclk_io_num==3);
    assert(c->max_transfer_sz==1024 && dma==SPI_DMA_CH_AUTO && !bus);
    ++starts;
    if (fail_bus) return ESP_FAIL;
    bus=true;
    return ESP_OK;
}
esp_err_t spi_bus_free(spi_host_device_t host)
{
    assert(host==SPI2_HOST && bus && !attached);
    if (fail_free) return ESP_FAIL;
    bus=false;
    return ESP_OK;
}
esp_err_t gpio_reset_pin(gpio_num_t pin) {
    assert(eg_board_gpio_assignable(pin) && !bus); ++resets;
    return fail_reset && pin==4 ? ESP_FAIL : ESP_OK;
}
esp_err_t sdspi_host_init(void) { assert(bus); return ESP_OK; }
esp_err_t sdspi_host_init_device(const sdspi_device_config_t *c, sdspi_dev_handle_t *h)
{
    assert(bus && !attached && c->host_id==SPI2_HOST && c->gpio_cs==11);
    assert(c->gpio_cd==-1 && c->gpio_wp==-1 && c->gpio_int==-1);
    if (fail_attach) return ESP_FAIL;
    *h=0; /* zero is a legitimate SDK handle */
    attached=true;
    return ESP_OK;
}
esp_err_t sdspi_host_remove_device(sdspi_dev_handle_t h)
{ assert(h==0 && attached && bus && !disk && !mounted); attached=false; return ESP_OK; }
esp_err_t sdspi_host_get_real_freq(sdspi_dev_handle_t h, int *khz)
{ assert(h==0 && attached); *khz=1000; return ESP_OK; }
esp_err_t sdmmc_card_init(const sdmmc_host_t *h, sdmmc_card_t *c)
{
    assert(attached && h->slot==0 && h->max_freq_khz==1000);
    if (missing) return ESP_ERR_NOT_FOUND;
    c->is_mem=true; c->csd.capacity=1024; c->csd.sector_size=512; return ESP_OK;
}
esp_err_t sdmmc_get_status(sdmmc_card_t *c) { assert(attached && c->is_mem); return ESP_OK; }
esp_err_t sdmmc_read_sectors(sdmmc_card_t *c, void *b, size_t start, size_t count)
{
    assert(c->is_mem && attached && start==0 && count==1);
    if (fail_read) return ESP_FAIL;
    memcpy(b,media,512); return ESP_OK;
}
esp_err_t sdmmc_write_sectors(sdmmc_card_t *c,const void *b,size_t start,size_t count)
{ assert(c->is_mem && attached && start==0 && count==1); ++writes; memcpy(media,b,512); return ESP_OK; }
esp_err_t ff_diskio_get_drive(BYTE *d) { assert(!disk); *d=0; return ESP_OK; }
void ff_diskio_register(BYTE d,const ff_diskio_impl_t *ops)
{ assert(d==0 && attached && !disk && ops); disk=ops; }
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

int main(int argc, char **argv)
{
    assert(argc==2);
    bool reset_failure=!strcmp(argv[1],"reset-fail");
    eg_resources_t resources;
    const eg_resource_policy_t policy = {
        .gpio=(UINT64_C(1)<<3)|(UINT64_C(1)<<4)|(UINT64_C(1)<<6)|(UINT64_C(1)<<11),
        .controllers={[EG_RESOURCE_SPI-1]=2}
    };
    eg_resources_init(&resources,&policy);
    board.routing_verified=false;
    assert(!eg_storage_sdspi_provider(&resources,7));
    board.routing_verified=true;
    device.driver="spi";
    assert(!eg_storage_sdspi_provider(&resources,7));
    device.driver="storage-sdspi";
    device.config.spi.mode=1;
    assert(!eg_storage_sdspi_provider(&resources,7));
    device.config.spi.mode=0;
    device.config.spi.cs=3;
    assert(!eg_storage_sdspi_provider(&resources,7));
    device.config.spi.cs=11;
    const eg_storage_provider_t *p=eg_storage_sdspi_provider(&resources,7);
    assert(p && p->id==EG_STORAGE_SDSPI_VOLUME && (p->capabilities&EG_STORAGE_REMOVABLE));
    eg_storage_t s={0};
    eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_STORAGE));
    assert(eg_storage_init(&s,p,1,&caps, NULL)==ESP_OK && !resources.count && !starts);
    uint8_t id=p->id;
    const eg_resource_key_t spi={EG_RESOURCE_SPI,SPI2_HOST};
    assert(eg_storage_format(&s,id,true)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_resources_claim(&resources,7,&spi,1));
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !starts && resources.count==1);
    assert(eg_resources_release(&resources,7,&spi,1));
    assert(eg_resources_claim(&resources,3,&spi,1));
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !starts && resources.count==1);
    assert(eg_resources_release(&resources,3,&spi,1));
    fail_bus=true;
    assert(eg_storage_mount(&s,id,true)==ESP_FAIL && !resources.count && !bus);
    fail_bus=false; fail_attach=true;
    assert(eg_storage_mount(&s,id,true)==ESP_FAIL && !resources.count && !bus && resets==4);
    fail_attach=false; missing=true;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_NOT_FOUND && !resources.count && !attached);
    missing=false; blank=true;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_NOT_FOUND && !resources.count && !disk && !mounted);
    blank=false;
    assert(eg_storage_mount(&s,id,true)==ESP_OK && resources.count==5 && caps.ready);
    assert(!eg_resources_claim(&resources,3,&spi,1));
    eg_fs_handle_t h;
    BYTE data[512];
    memset(data,0xa5,sizeof(data));
    size_t n;
    assert(disk->read(0,data,1024,1)==RES_PARERR);
    assert(disk->read(0,data,0,9)==RES_PARERR);
    DWORD capacity=0;
    assert(disk->ioctl(0,GET_SECTOR_COUNT,&capacity)==RES_OK && capacity==1024);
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
    fail_free=!reset_failure;
    fail_reset=reset_failure;
    assert(eg_storage_unmount(&s,id)==ESP_FAIL && resources.count==5 &&
           bus==!reset_failure && !attached && !disk);
    assert(eg_storage_status(&s,id)->state==EG_VOLUME_QUARANTINED && !caps.ready);
    assert(eg_storage_mount(&s,id,false)==ESP_ERR_INVALID_STATE);
    assert(eg_storage_shutdown(&s)==ESP_FAIL);
    return 0;
}
