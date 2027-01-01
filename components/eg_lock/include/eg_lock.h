#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { EG_DEVICE=0, EG_SAFE=1, EG_MAX_ROWS=96, EG_KDF_COST=120000 };
enum { EG_OK, EG_MISSING, EG_AUTH, EG_IO, EG_BUSY, EG_INVALID, EG_FULL, EG_DENIED };
typedef struct {
    char name[41],user[65],value[257],note[97],expiry[25],category[33],origin[97];
    uint8_t preview[2][192];
    uint32_t id;
    uint8_t kind,grant,private_card,favorite,color,encoding,reserved[2];
} eg_record_t;
/* The backend atomically replaces one private object. Reads report missing
 * separately from damage. No UI-supplied path ever enters this interface. */
typedef int (*eg_private_io_t)(unsigned slot,bool write,void *buf,size_t *size);
typedef struct {
    eg_record_t *rows;
    unsigned count,capacity,attempts;
    uint32_t revision;
    uint64_t retry;
    uint8_t key[32],salt[16];
    bool configured,broken,open;
} eg_book_t;
typedef struct {
    eg_book_t book[2];
    eg_private_io_t io;
    uint8_t audit[8],audit_next;
    unsigned epoch,denied,peak,limit;
    bool locked,permitted;
} eg_lock_t;
extern eg_lock_t eg_lock;
void eg_lock_init(eg_private_io_t,unsigned);
unsigned eg_private_limit(unsigned);
unsigned eg_private_committed(void);
void eg_lock_close(unsigned);
void eg_lock_all(void);
void eg_wipe(void *,size_t);
enum { EG_OPEN,EG_CREATE,EG_RESTORE,EG_ROTATE };
int eg_auth_start(unsigned,unsigned,const char *,const char *,uint64_t);
bool eg_auth_pending(void);
bool eg_auth_poll(uint64_t,int *);
void eg_auth_cancel(void);
int eg_unlock(unsigned,const char *,uint64_t,bool);
int eg_change(unsigned,const char *,const char *,uint64_t);
int eg_record_save(unsigned,unsigned,const eg_record_t *);
int eg_card_first(unsigned);
int eg_record_delete(unsigned,unsigned);
int eg_book_backup(unsigned);
int eg_book_restore(unsigned,const char *,uint64_t);
int eg_native_private(unsigned,bool,void *,size_t *);
#ifdef __cplusplus
}
#endif
