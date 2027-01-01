/* Session invalidation and administrative boundaries adapted from Callisto
 * 38e51cb vault_manager and pin_lock_screen. See simulator/CALLISTO-LICENSE.txt.
 * Private format v1. This is not a Callisto storage format. */
#include "eg_lock.h"
#include <string.h>
#include <stdlib.h>
#ifndef ESP_PLATFORM
#include <openssl/rand.h>
#else
#include "esp_random.h"
#endif
#if defined(ESP_PLATFORM) || defined(EG_MBED_HOST)
#include "mbedtls/gcm.h"
#include "mbedtls/pkcs5.h"
#ifdef ESP_PLATFORM
#include "nvs.h"
#endif
#else
#include <openssl/evp.h>
#endif
eg_lock_t eg_lock;
#include "budget.inc"
void eg_wipe(void *p,size_t n){volatile uint8_t *b=p;while(n--)*b++=0;}
static bool random_bytes(void *p,size_t n){
#ifdef ESP_PLATFORM
    esp_fill_random(p,n);return true;
#else
    return RAND_bytes(p,(int)n)==1;
#endif
}
static bool derive(const char *phrase,const uint8_t *salt,uint8_t *out){
#if defined(ESP_PLATFORM) || defined(EG_MBED_HOST)
    return !mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,(const unsigned char *)phrase,
        strlen(phrase),salt,16,EG_KDF_COST,32,out);
#else
    return PKCS5_PBKDF2_HMAC(phrase,(int)strlen(phrase),salt,16,EG_KDF_COST,EVP_sha256(),32,out)==1;
#endif
}
typedef struct {
    uint8_t magic[4],salt[16],nonce[12];
    uint32_t revision;
    uint8_t tag[16];
    eg_record_t data[];
} page_t;
_Static_assert(sizeof(page_t)==52 && sizeof(eg_record_t)==1012,"Check private format before changing ABI");
static bool crypt_page(bool write,page_t *p,uint8_t *key,eg_record_t *data,size_t n){
    const size_t aad=offsetof(page_t,tag);
    uint8_t *in=write?(uint8_t*)data:(uint8_t*)p->data;
    uint8_t *out=write?(uint8_t*)p->data:(uint8_t*)data;
#if defined(ESP_PLATFORM) || defined(EG_MBED_HOST)
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
    if(!rc)rc=write?mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n,p->nonce,12,
        (const uint8_t*)p,aad,in,out,16,p->tag):
        mbedtls_gcm_auth_decrypt(&ctx,n,p->nonce,12,(const uint8_t*)p,aad,p->tag,16,in,out);
    mbedtls_gcm_free(&ctx);return !rc;
#else
    EVP_CIPHER_CTX *ctx=EVP_CIPHER_CTX_new();int len=0;
    uint8_t tail[16];
    bool ok=ctx && EVP_CipherInit_ex(ctx,EVP_aes_256_gcm(),NULL,key,p->nonce,write)==1 &&
        EVP_CipherUpdate(ctx,NULL,&len,(const uint8_t*)p,aad)==1 &&
        EVP_CipherUpdate(ctx,out,&len,in,(int)n)==1 &&
        (write || EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,16,p->tag)==1) &&
        EVP_CipherFinal_ex(ctx,tail,&len)==1 &&
        (!write || EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_GET_TAG,16,p->tag)==1);
    EVP_CIPHER_CTX_free(ctx);eg_wipe(tail,sizeof tail);return ok;
#endif
}
#ifdef ESP_PLATFORM
int eg_native_private(unsigned slot,bool write,void *buf,size_t *size){
    static const char *const keys[]={"pin","safe","pin_delay","safe_delay","pin_copy","safe_copy"};
    if(slot>=6)return EG_INVALID;
    nvs_handle_t h;
    esp_err_t e=nvs_open("eg_private",write?NVS_READWRITE:NVS_READONLY,&h);
    if(e)return e==ESP_ERR_NVS_NOT_FOUND?EG_MISSING:EG_IO;
    e=write?nvs_set_blob(h,keys[slot],buf,*size):nvs_get_blob(h,keys[slot],buf,size);
    if(!e && write)e=nvs_commit(h);
    nvs_close(h);
    return !e?EG_OK:e==ESP_ERR_NVS_NOT_FOUND?EG_MISSING:EG_IO;
}
#endif
static void dispose(eg_book_t *b){
    if(b->rows){eg_wipe(b->rows,b->capacity*sizeof(eg_record_t));free(b->rows);}
    b->rows=NULL;b->count=b->capacity=0;b->open=false;
    eg_wipe(b->key,sizeof b->key);
}
void eg_lock_close(unsigned i){
    if(i>1)return;
    dispose(&eg_lock.book[i]);release_book(i);eg_lock.epoch++;
    if(i==EG_SAFE)eg_lock.permitted=false;
}
void eg_lock_all(void){
    eg_auth_cancel();
    eg_lock_close(0);eg_lock_close(1);
    eg_lock.locked=eg_lock.book[0].configured || eg_lock.book[0].broken;
}
static uint64_t delay(unsigned n){return n<3?0:UINT64_C(1000000)<<(n>9?6:n-3);}
void eg_lock_init(eg_private_io_t io,unsigned limit){
    eg_lock_all();
#ifdef EG_PRIVATE_CONFIG
    configure(limit,&eg_budget_config[EG_POOL_BUFFERS]);
#else
    configure(limit,NULL);
#endif
    eg_lock=(eg_lock_t){.io=io,.epoch=eg_lock.epoch+1,.limit=(unsigned)pool.capacity};
    for(unsigned i=0;i<2;i++){
        eg_book_t *b=&eg_lock.book[i];size_t n=0;
        int e=io?io(i,false,NULL,&n):EG_IO;
        b->configured=e==EG_OK;
        b->broken=e!=EG_MISSING && (e || n<sizeof(page_t) || n>sizeof(page_t)+EG_MAX_ROWS*sizeof(eg_record_t));
        n=sizeof b->attempts;e=io?io(i+2,false,&b->attempts,&n):EG_IO;
        if(e!=EG_MISSING && (e || n!=sizeof b->attempts))b->broken=true;
        b->retry=delay(b->attempts);
    }
    eg_lock_all();
}
static unsigned capacity(unsigned i){
    unsigned n=(eg_private_limit(i)>512?(eg_private_limit(i)-512)/(4*sizeof(eg_record_t)):0),max=i?24:EG_MAX_ROWS;
    return n>max?max:n;
}
static int commit(unsigned i,eg_book_t *b){
    size_t n=sizeof(page_t)+b->count*sizeof(eg_record_t);
    page_t *p=calloc(1,n);
    if(!p)return EG_BUSY;
    memcpy(p->magic,"EG1",3);p->magic[3]=(uint8_t)i;
    memcpy(p->salt,b->salt,16);p->revision=b->revision+1;
    int rc=EG_IO;
    if(random_bytes(p->nonce,12) && crypt_page(true,p,b->key,b->rows,n-sizeof(*p)))
        rc=eg_lock.io(i,true,p,&n);
    if(!rc){b->revision=p->revision;b->configured=true;eg_lock.epoch++;}
    eg_wipe(p,n);free(p);return rc;
}
static bool valid_row(const eg_record_t *r){
    return r->name[0] && !r->name[40] && !r->user[64] && !r->value[256] &&
        !r->note[96] && !r->expiry[24] && !r->category[32] && !r->origin[96] &&
        r->kind<=13 && r->grant<=15 && r->private_card<=1;
}
static bool valid_phrase(unsigned i,const char *s){
    if(!s || strlen(s)>64)return false;
    if(i)return strlen(s)>=12;
    return strlen(s)>=6 && strlen(s)<=12 && strspn(s,"0123456789")==strlen(s);
}
typedef struct {uint8_t salt[16],key[32];} derived_t;
static bool material(const char *phrase,uint8_t *salt,uint8_t *key,bool fresh,const derived_t *prepared){
    if(!prepared)return (!fresh || random_bytes(salt,16)) && derive(phrase,salt,key);
    if(!fresh && memcmp(salt,prepared->salt,16))return false;
    memcpy(salt,prepared->salt,16);memcpy(key,prepared->key,32);
    return true;
}
static int attempt(unsigned i,const char *phrase,uint64_t now,bool create,bool restore,eg_book_t *draft,const derived_t *prepared){
    eg_book_t *b=&eg_lock.book[i];
    if(!eg_lock.io || b->broken || (i && eg_lock.locked))return EG_DENIED;
    if(b->retry>now)return EG_BUSY;
    if(!valid_phrase(i,phrase) || ((restore || create)==b->configured))return EG_INVALID;
    draft->capacity=capacity(i);
    if(!draft->capacity)return EG_BUSY;
    size_t max=sizeof(page_t)+draft->capacity*sizeof(eg_record_t),n=max;
    page_t *p=calloc(1,max);
    draft->rows=calloc(draft->capacity,sizeof(eg_record_t));
    int rc=EG_BUSY;
    if(!p || !draft->rows)goto done;
    if(max*2>eg_lock.peak)eg_lock.peak=(unsigned)(max*2);
    if(create){
        rc=material(phrase,draft->salt,draft->key,true,prepared)?commit(i,draft):EG_IO;
    }else{
        rc=eg_lock.io(i+(restore?4:0),false,p,&n);
        if(rc)goto done;
        if(n<sizeof(*p) || n>max || (n-sizeof(*p))%sizeof(eg_record_t) ||
           memcmp(p->magic,"EG1",3) || p->magic[3]!=i){rc=EG_IO;goto done;}
        memcpy(draft->salt,p->salt,16);
        if(!material(phrase,draft->salt,draft->key,false,prepared)){rc=EG_IO;goto done;}
        if(!crypt_page(false,p,draft->key,draft->rows,n-sizeof(*p))){rc=EG_AUTH;goto done;}
        draft->count=(unsigned)((n-sizeof(*p))/sizeof(eg_record_t));draft->revision=p->revision;
        for(unsigned j=0;j<draft->count;j++)if(!valid_row(draft->rows+j)){rc=EG_IO;goto done;}
        if(restore)rc=commit(i,draft);
    }
done:
    if(p){eg_wipe(p,max);free(p);}
    if(rc==EG_AUTH || (!rc && b->attempts)){
        b->attempts=rc?(b->attempts<10?b->attempts+1:10):0;
        b->retry=now+delay(b->attempts);
        size_t bytes=sizeof b->attempts;
        if(eg_lock.io(i+2,true,&b->attempts,&bytes)){b->broken=true;rc=EG_IO;}
    }
    return rc;
}
static int open_book(unsigned i,const char *phrase,uint64_t now,bool create,bool restore,const derived_t *prepared){
    if(i>1)return EG_INVALID;
    bool held=slots[i].state==EG_GRANT_ACTIVE;
    if(!reserve_book(i))return EG_BUSY;
    eg_book_t d={0};int rc=attempt(i,phrase,now,create,restore,&d,prepared);
    if(rc){dispose(&d);if(!held)release_book(i);eg_lock.denied++;return rc;}
    dispose(&eg_lock.book[i]);eg_lock.epoch++;
    if(i)eg_lock.permitted=false;
    d.configured=d.open=true;eg_lock.book[i]=d;eg_wipe(&d,sizeof d);
    if(!i)eg_lock.locked=false;
    return EG_OK;
}
int eg_unlock(unsigned i,const char *p,uint64_t now,bool create){return open_book(i,p,now,create,false,NULL);}
int eg_book_restore(unsigned i,const char *p,uint64_t now){return open_book(i,p,now,false,true,NULL);}
int eg_book_backup(unsigned i){
    if(i>1 || !eg_lock.book[i].open || eg_lock.locked)return EG_DENIED;
    size_t n=0;
    int rc=eg_lock.io(i,false,NULL,&n);
    if(rc || !n || n>eg_private_limit(i))return EG_IO;
    const size_t cap=n;
    void *buf=malloc(n);if(!buf)return EG_BUSY;
    rc=eg_lock.io(i,false,buf,&n);
    if(!rc){
        eg_book_t *b=&eg_lock.book[i];
        page_t *page=buf;
        eg_record_t *check=calloc(b->capacity,sizeof(*check));
        if(!check)rc=EG_BUSY;
        else{
            if(n!=sizeof(*page)+b->count*sizeof(*check) || page->revision!=b->revision ||
               !crypt_page(false,page,b->key,check,n-sizeof(*page)) ||
               memcmp(check,b->rows,b->count*sizeof(*check)))rc=EG_AUTH;
            eg_wipe(check,b->capacity*sizeof(*check));free(check);
        }
    }
    if(!rc)rc=eg_lock.io(i+4,true,buf,&n);
    eg_wipe(buf,cap);free(buf);return rc;
}
static int change_book(unsigned i,const char *old,const char *next,uint64_t now,const derived_t *prepared){
    if(i>1 || !valid_phrase(i,next) || !eg_lock.book[i].open || eg_lock.locked)return EG_DENIED;
    eg_book_t d={0};int rc=attempt(i,old,now,false,false,&d,prepared);
    if(!rc)rc=material(next,d.salt,d.key,true,prepared?prepared+1:NULL)?commit(i,&d):EG_IO;
    dispose(&d);if(!rc)eg_lock_close(i);
    return rc;
}
int eg_change(unsigned i,const char *old,const char *next,uint64_t now){
    return change_book(i,old,next,now,NULL);
}
#include "async.inc"
int eg_record_save(unsigned i,unsigned index,const eg_record_t *r){
    if(i>1 || eg_lock.locked || !r || !valid_row(r) || (i && r->kind>7))return EG_INVALID;
    eg_book_t *b=&eg_lock.book[i];
    if(!b->open || (i && eg_lock.permitted) || index>b->count)return EG_DENIED;
    if(index>=b->capacity)return EG_FULL;
    for(unsigned j=0;j<b->count;j++)if(j!=index && !strcmp(b->rows[j].name,r->name))return EG_INVALID;
    bool add=index==b->count;
    eg_record_t old=b->rows[index];
    b->rows[index]=*r;b->rows[index].id=add?b->revision+1:old.id;
    if(i && r->kind==7){
        if(add || old.kind!=7){
            if(!random_bytes(b->rows[index].preview[0],32)){
                b->rows[index]=old;eg_wipe(&old,sizeof old);return EG_IO;
            }
        }else memcpy(b->rows[index].preview[0],old.preview[0],32);
        eg_wipe(b->rows[index].value,sizeof b->rows[index].value);
    }
    if(add)b->count++;
    int rc=commit(i,b);
    if(rc){if(add)b->count--;b->rows[index]=old;}
    eg_wipe(&old,sizeof old);return rc;
}
int eg_card_first(unsigned index){
    eg_book_t *b=&eg_lock.book[0];
    if(eg_lock.locked || !b->open || index>=b->count)return EG_DENIED;
    if(!index)return EG_OK;
    eg_record_t card=b->rows[index];
    size_t n=index*sizeof card;
    memmove(b->rows+1,b->rows,n);
    b->rows[0]=card;
    int rc=commit(0,b);
    if(rc){memmove(b->rows,b->rows+1,n);b->rows[index]=card;}
    eg_wipe(&card,sizeof card);
    return rc;
}
int eg_record_delete(unsigned i,unsigned index){
    if(i>1 || eg_lock.locked || (i && eg_lock.permitted))return EG_DENIED;
    eg_book_t *b=&eg_lock.book[i];if(!b->open || index>=b->count)return EG_DENIED;
    eg_record_t old=b->rows[index];
    size_t n=(--b->count-index)*sizeof(old);
    memmove(b->rows+index,b->rows+index+1,n);eg_wipe(b->rows+b->count,sizeof old);
    int rc=commit(i,b);
    if(rc){memmove(b->rows+index+1,b->rows+index,n);b->rows[index]=old;b->count++;}
    eg_wipe(&old,sizeof old);return rc;
}
