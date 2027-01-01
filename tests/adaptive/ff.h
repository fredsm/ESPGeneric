#pragma once
#include <stdint.h>
#define FF_MAX_SS 512
#define FF_MIN_SS 512
#define FF_FS_TINY 1
#define FF_FS_LOCK 4
#define FF_VOLUMES 2
#define FF_FS_EXFAT 0
enum {FR_OK, FR_NO_FILE, FR_NO_PATH, FR_NO_FILESYSTEM, FR_INVALID_NAME, FR_INVALID_PARAMETER,
      FR_EXIST, FR_INVALID_OBJECT, FR_LOCKED, FR_INVALID_DRIVE, FR_NOT_ENABLED, FR_NOT_READY,
      FR_DENIED, FR_WRITE_PROTECTED, FR_NOT_ENOUGH_CORE, FR_TOO_MANY_OPEN_FILES, FR_TIMEOUT,
      FR_DISK_ERR, FR_INT_ERR};
enum {FA_READ=1, FA_WRITE=2, FA_CREATE_NEW=4, FA_CREATE_ALWAYS=8, FA_OPEN_ALWAYS=16,
      FM_FAT=1, FM_SFD=2, AM_DIR=16};
typedef uint8_t BYTE;
typedef uint32_t UINT, DWORD, FSIZE_t;
typedef int FRESULT;
typedef struct { unsigned csize, n_fatent; } FATFS;
typedef struct { unsigned pos, size; } FIL;
typedef struct { unsigned pos; } FF_DIR;
typedef struct { BYTE fmt, n_fat; } MKFS_PARM;
typedef struct { BYTE fattrib; unsigned fsize; char fname[256]; } FILINFO;
#define f_tell(f) ((f)->pos)
#define f_size(f) ((f)->size)
FRESULT f_getfree(const char *, DWORD *, FATFS **);
FRESULT f_mount(FATFS *, const char *, int);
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
