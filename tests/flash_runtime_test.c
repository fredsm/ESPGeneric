/* Native provider adapter tests using deterministic simulated media.
 * Hardware endurance/power loss and real FAT on flash need board tests. */
#include "eg_storage_flash.h"
#include "eg_fs.h"
#include "flash_sdk.h"
#include <assert.h>
#include <string.h>

static esp_partition_t partition = {.address=0x113000, .size=0x100000};
static bool held, registered, attached, formatted, exists, fail_stop, fail_register, fail_format, fail_read;
static unsigned formats, mounts;
static char data[32], filename[32];
static FSIZE_t length;
static void drive(const char *p) { assert(p[0]=='1' && p[1]==':'); }
static void path(const char *p) { drive(p); assert(p[2]=='/'); }
const esp_partition_t *esp_partition_find_first(int t, int s, const char *label)
{ assert(t==1 && s==0x81 && !strcmp(label,"eg_data")); return &partition; }
esp_err_t ff_diskio_get_drive(BYTE *d) { assert(!registered); *d=1; return ESP_OK; }
esp_err_t wl_mount(const esp_partition_t *p, wl_handle_t *w)
{ assert(p==&partition && !held); held=true; *w=7; ++mounts; return ESP_OK; }
esp_err_t wl_unmount(wl_handle_t w)
{ assert(w==7 && held && !registered && !attached); if (fail_stop) return ESP_FAIL; held=false; return ESP_OK; }
esp_err_t ff_diskio_register_wl_partition(BYTE d, wl_handle_t w)
{ assert(d==1 && w==7 && held && !registered); if (fail_register) return ESP_FAIL; registered=true; return ESP_OK; }
void ff_diskio_unregister(BYTE d) { assert(d==1 && registered && !attached); registered=false; }
void ff_diskio_clear_pdrv_wl(wl_handle_t w) { assert(w==7 && !registered); }
FRESULT f_mount(FATFS *fs, const char *d, BYTE opt)
{ drive(d); assert(registered); if (!fs) { assert(attached && !opt); attached=false; return FR_OK; }
  assert(!attached && opt==1); attached=true; return formatted?FR_OK:FR_NO_FILESYSTEM; }
FRESULT f_mkfs(const char *d, const MKFS_PARM *p, void *work, UINT n)
{ drive(d); assert(held && registered && !attached && work && n==512 && p->n_fat==2 && p->fmt==(FM_FAT|FM_SFD));
  ++formats; if (fail_format) return FR_DISK_ERR; formatted=true; exists=false; length=0; return FR_OK; }
FRESULT f_open(FIL *f, const char *p, BYTE mode)
{ path(p); assert(attached);
  bool same=exists && !strcmp(p+3,filename);
  if ((mode&FA_CREATE_NEW) && same) return FR_EXIST;
  if (!same && !(mode&(FA_CREATE_NEW|FA_CREATE_ALWAYS|FA_OPEN_ALWAYS))) return FR_NO_FILE;
  if (!same || (mode&FA_CREATE_ALWAYS)) { assert(strlen(p+3)<sizeof(filename)); strcpy(filename,p+3); length=0; exists=true; }
  f->size=length; f->mode=mode; return FR_OK; }
FRESULT f_close(FIL *f) { (void)f; assert(attached); return FR_OK; }
FRESULT f_truncate(FIL *f) { length=f->size=f->pos; return FR_OK; }
FRESULT f_lseek(FIL *f, FSIZE_t off) { assert(off<=f->size); f->pos=off; return FR_OK; }
FRESULT f_read(FIL *f, void *b, UINT n, UINT *done)
{ assert(f->mode&FA_READ); if (fail_read) { *done=0; return FR_DISK_ERR; } if(n>f->size-f->pos)n=f->size-f->pos; memcpy(b,data+f->pos,n); f->pos+=n; *done=n; return FR_OK; }
FRESULT f_write(FIL *f, const void *b, UINT n, UINT *done)
{ assert(f->mode&FA_WRITE); if(n>sizeof(data)-f->pos)n=sizeof(data)-f->pos; memcpy(data+f->pos,b,n); f->pos+=n;
  if(f->pos>length)length=f->pos;
  f->size=length; *done=n; return FR_OK; }
FRESULT f_opendir(FF_DIR *d,const char *p) { path(p); assert(attached); d->index=0; return FR_OK; }
FRESULT f_closedir(FF_DIR *d) { (void)d; assert(attached); return FR_OK; }
FRESULT f_readdir(FF_DIR *d,FILINFO *i)
{ memset(i,0,sizeof(*i)); if(exists && !d->index++) { strcpy(i->fname,filename); i->fsize=length; } return FR_OK; }
FRESULT f_stat(const char *p,FILINFO *i)
{ path(p); if(!exists || strcmp(p+3,filename))return FR_NO_FILE; memset(i,0,sizeof(*i)); i->fsize=length; return FR_OK; }
FRESULT f_mkdir(const char *p) { path(p); return FR_OK; }
FRESULT f_unlink(const char *p) { path(p); if(!exists || strcmp(p+3,filename))return FR_NO_FILE; exists=false; return FR_OK; }
FRESULT f_rename(const char *a,const char *b)
{ path(a); path(b); if(!exists || strcmp(a+3,filename))return FR_NO_FILE;
  if(!strcmp(a,b))return FR_EXIST;
  assert(strlen(b+3)<sizeof(filename)); strcpy(filename,b+3); return FR_OK; }

int main(void)
{
    const uint8_t id=EG_STORAGE_FLASH_VOLUME;
    eg_storage_t s={0};
    eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_STORAGE));
    assert(eg_storage_init(&s,eg_storage_flash_provider(),1,&caps, NULL)==ESP_OK);
    assert(!mounts && !formats && !caps.ready);
    assert(eg_storage_format(&s,id,false)==ESP_ERR_INVALID_ARG && !mounts);
    partition.address=0x110000;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_INVALID_STATE && !mounts);
    partition.address=0x113000;
    fail_register=true;
    assert(eg_storage_mount(&s,id,true)==ESP_FAIL && !held && !registered);
    fail_register=false;
    assert(eg_storage_mount(&s,id,true)==ESP_ERR_NOT_FOUND);
    assert(!held && !registered && !attached && !formats && !caps.ready);
    fail_format=true;
    assert(eg_storage_format(&s,id,true)==ESP_FAIL && !held && !registered && !attached);
    fail_format=false;
    assert(eg_storage_format(&s,id,true)==ESP_OK && formats==2 && !held && !caps.ready);
    assert(eg_storage_mount(&s,id,true)==ESP_OK && caps.ready);
    assert(eg_storage_format(&s,id,true)==ESP_ERR_INVALID_STATE);
    eg_fs_handle_t h;
    size_t n;
    uint64_t pos;
    assert(eg_fs_open(&s, 1,id,"test",EG_FS_OPEN_WRITE|EG_FS_OPEN_CREATE,&h)==ESP_OK);
    assert(eg_fs_write(&s, 1,h,"abc",3,&n)==ESP_OK && n==3);
    assert(eg_fs_seek(&s, 1,h,INT64_MIN,EG_FS_SEEK_END,&pos)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_seek(&s, 1,h,4,EG_FS_SEEK_SET,&pos)==ESP_ERR_INVALID_ARG);
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    assert(eg_fs_open(&s, 1,id,"test",EG_FS_OPEN_WRITE|EG_FS_OPEN_APPEND,&h)==ESP_OK);
    assert(eg_fs_seek(&s, 1,h,0,EG_FS_SEEK_SET,&pos)==ESP_OK);
    assert(eg_fs_write(&s, 1,h,"d",1,&n)==ESP_OK && n==1);
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    assert(eg_fs_open(&s, 1,id,"test",EG_FS_OPEN_WRITE|EG_FS_OPEN_CREATE|EG_FS_OPEN_EXCLUSIVE,&h)!=ESP_OK && !h);
    assert(eg_fs_rename(&s,id,"test","saved")==ESP_OK);
    assert(eg_storage_unmount(&s,id)==ESP_OK && !held && !caps.ready);
    assert(eg_storage_mount(&s,id,false)==ESP_OK);
    assert(eg_fs_open(&s, 1,id,"saved",EG_FS_OPEN_WRITE,&h)==ESP_ERR_NOT_SUPPORTED);
    assert(eg_fs_open(&s, 1,id,"saved",EG_FS_OPEN_READ,&h)==ESP_OK);
    char b[5]={0};
    assert(eg_fs_read(&s, 1,h,b,4,&n)==ESP_OK && n==4 && !strcmp(b,"abcd"));
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    eg_fs_info_t info;
    assert(eg_fs_stat(&s,id,"",&info)==ESP_OK && info.kind==EG_FS_DIRECTORY);
    assert(eg_fs_stat(&s,id,"saved",&info)==ESP_OK && info.size==4);
    eg_fs_dirent_t entry;
    bool end;
    assert(eg_fs_dir_open(&s, 1,id,"",&h)==ESP_OK);
    assert(eg_fs_dir_next(&s, 1,h,&entry,&end)==ESP_OK && !end && !strcmp(entry.name,"saved"));
    assert(eg_fs_dir_next(&s, 1,h,&entry,&end)==ESP_OK && end);
    assert(eg_fs_close(&s, 1,h)==ESP_OK);
    assert(eg_fs_remove(&s,id,"saved")==ESP_ERR_NOT_SUPPORTED);
    assert(eg_fs_open(&s,1,id,"saved",EG_FS_OPEN_READ,&h)==ESP_OK);
    fail_read=true;
    assert(eg_fs_read(&s,1,h,b,4,&n)==ESP_FAIL && !n);
    fail_read=false;
    assert(eg_fs_read(&s,1,h,b,4,&n)==ESP_ERR_INVALID_STATE && !n);
    assert(eg_fs_stat(&s,id,"saved",&info)==ESP_ERR_INVALID_STATE);
    assert(eg_fs_close(&s,1,h)==ESP_OK);
    assert(eg_storage_unmount(&s,id)==ESP_OK);
    assert(eg_storage_mount(&s,id,true)==ESP_OK);
    assert(eg_fs_open(&s, 1,id,"saved",EG_FS_OPEN_WRITE|EG_FS_OPEN_TRUNCATE,&h)==ESP_OK);
    assert(eg_fs_close(&s, 1,h)==ESP_OK && !length);
    fail_stop=true;
    assert(eg_storage_unmount(&s,id)==ESP_FAIL && held && !caps.ready);
    assert(eg_storage_status(&s,id)->state==EG_VOLUME_QUARANTINED);
    assert(eg_storage_format(&s,id,true)==ESP_ERR_INVALID_STATE && formats==2);
    assert(eg_storage_shutdown(&s)==ESP_FAIL);
    return 0;
}
