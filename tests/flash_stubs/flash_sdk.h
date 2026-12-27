#pragma once
/* Host-only SDK test doubles. Real native ABI is verified by both CI builds. */
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifndef ESP_ERR_TIMEOUT
#define ESP_ERR_TIMEOUT 0x107
#endif
typedef unsigned char BYTE;
typedef unsigned int UINT;
typedef uint32_t FSIZE_t;
typedef int wl_handle_t;
#define WL_INVALID_HANDLE (-1)
#define FF_DRV_NOT_USED 255
#define FF_MAX_SS 512
#define FF_MIN_SS 512
#define FF_FS_TINY 1
#define FF_FS_LOCK 4
#define FF_VOLUMES 2
#define FF_FS_EXFAT 0
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_PARTITION_SUBTYPE_DATA_FAT 0x81
typedef struct { uint32_t address, size; bool readonly, encrypted; } esp_partition_t;
const esp_partition_t *esp_partition_find_first(int, int, const char *);
esp_err_t wl_mount(const esp_partition_t *, wl_handle_t *);
esp_err_t wl_unmount(wl_handle_t);
esp_err_t ff_diskio_get_drive(BYTE *);
esp_err_t ff_diskio_register_wl_partition(BYTE, wl_handle_t);
void ff_diskio_unregister(BYTE);
void ff_diskio_clear_pdrv_wl(wl_handle_t);
typedef struct { int unused; } FATFS;
typedef struct { FSIZE_t pos, size; BYTE mode; } FIL;
typedef struct { unsigned index; } FF_DIR;
typedef struct { FSIZE_t fsize; BYTE fattrib; char fname[256]; } FILINFO;
typedef struct { BYTE fmt, n_fat; } MKFS_PARM;
typedef enum { FR_OK, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_NO_FILE,
    FR_NO_PATH, FR_INVALID_NAME, FR_DENIED, FR_EXIST, FR_INVALID_OBJECT,
    FR_WRITE_PROTECTED, FR_INVALID_DRIVE, FR_NOT_ENABLED, FR_NO_FILESYSTEM,
    FR_MKFS_ABORTED, FR_TIMEOUT, FR_LOCKED, FR_NOT_ENOUGH_CORE,
    FR_TOO_MANY_OPEN_FILES, FR_INVALID_PARAMETER } FRESULT;
#define FA_READ 1
#define FA_WRITE 2
#define FA_CREATE_NEW 4
#define FA_CREATE_ALWAYS 8
#define FA_OPEN_ALWAYS 16
#define FM_FAT 1
#define FM_SFD 8
#define AM_DIR 16
#define f_size(f) ((f)->size)
#define f_tell(f) ((f)->pos)
FRESULT f_mount(FATFS *, const char *, BYTE);
FRESULT f_mkfs(const char *, const MKFS_PARM *, void *, UINT);
FRESULT f_open(FIL *, const char *, BYTE);
FRESULT f_close(FIL *);
FRESULT f_truncate(FIL *);
FRESULT f_lseek(FIL *, FSIZE_t);
FRESULT f_read(FIL *, void *, UINT, UINT *);
FRESULT f_write(FIL *, const void *, UINT, UINT *);
FRESULT f_opendir(FF_DIR *, const char *);
FRESULT f_closedir(FF_DIR *);
FRESULT f_readdir(FF_DIR *, FILINFO *);
FRESULT f_stat(const char *, FILINFO *);
FRESULT f_mkdir(const char *);
FRESULT f_unlink(const char *);
FRESULT f_rename(const char *, const char *);

typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef BYTE DSTATUS;
typedef enum { RES_OK, RES_ERROR, RES_WRPRT, RES_NOTRDY, RES_PARERR } DRESULT;
#define STA_NOINIT 1
#define STA_PROTECT 4
#define CTRL_SYNC 0
#define GET_SECTOR_COUNT 1
#define GET_SECTOR_SIZE 2
#define GET_BLOCK_SIZE 3
typedef struct {
    DSTATUS (*init)(BYTE);
    DSTATUS (*status)(BYTE);
    DRESULT (*read)(BYTE, BYTE *, DWORD, UINT);
    DRESULT (*write)(BYTE, const BYTE *, DWORD, UINT);
    DRESULT (*ioctl)(BYTE, BYTE, void *);
} ff_diskio_impl_t;
void ff_diskio_register(BYTE, const ff_diskio_impl_t *);
