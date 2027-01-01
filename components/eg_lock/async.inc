/* Single producer (UI), one short-lived worker. Only derived material crosses
 * the boundary. The worker never accesses a book, storage or shell state. */
#include <stdatomic.h>
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#elif defined(_WIN32)
#include <windows.h>
#else
#include <pthread.h>
#endif
enum { IDLE,WORKING,CANCELLED,READY };
static atomic_int state;
/* Only the UI touches this lease. The worker uses fixed input/output buffers. */
static int provisional=-1;
static int rollback(int result){
    if(provisional>=0)release_book((unsigned)provisional);
    provisional=-1;return result;
}
static struct {
    unsigned book,action,epoch;
    char phrase[2][65];
    derived_t keys[2];
    bool ok;
} job;

static void clear_job(void){
    eg_wipe(&job,sizeof job);
    atomic_store(&state,IDLE);
}
void eg_auth_cancel(void){
    rollback(EG_OK);
    int expected=WORKING;
    if(!atomic_compare_exchange_strong(&state,&expected,CANCELLED) && expected==READY)clear_job();
}
bool eg_auth_pending(void){return atomic_load(&state)!=IDLE;}

static void compute(void){
    job.ok=true;
    for(unsigned j=0;j<(job.action==EG_ROTATE?2u:1u);j++){
        if(atomic_load(&state)!=WORKING ||
           !derive(job.phrase[j],job.keys[j].salt,job.keys[j].key)){job.ok=false;break;}
    }
    int expected=WORKING;
    if(!atomic_compare_exchange_strong(&state,&expected,READY))clear_job();
}
#ifdef ESP_PLATFORM
static void worker(void *unused){(void)unused;compute();vTaskDelete(NULL);}
static bool spawn_worker(void){
    return xTaskCreate(worker,"private-kdf",6144,NULL,1,NULL)==pdPASS;
}
#elif defined(_WIN32)
static DWORD WINAPI worker(void *unused){(void)unused;compute();return 0;}
static bool spawn_worker(void){
    HANDLE handle=CreateThread(NULL,0,worker,NULL,0,NULL);
    if(!handle)return false;
    CloseHandle(handle);return true;
}
#else
static void *worker(void *unused){(void)unused;compute();return NULL;}
static bool spawn_worker(void){
    pthread_t thread;
    if(pthread_create(&thread,NULL,worker,NULL))return false;
    pthread_detach(thread);return true;
}
#endif

int eg_auth_start(unsigned i,unsigned action,const char *phrase,const char *next,uint64_t now){
    if(eg_auth_pending())return EG_BUSY;
    if(i>1 || action>EG_ROTATE || !valid_phrase(i,phrase) ||
       (action==EG_ROTATE && !valid_phrase(i,next)))return EG_INVALID;
    eg_book_t *b=eg_lock.book+i;
    if(!eg_lock.io || (i && eg_lock.locked) || b->broken ||
       (action==EG_ROTATE && !b->open))return EG_DENIED;
    if(b->retry>now || !capacity(i))return EG_BUSY;
    if((action==EG_CREATE || action==EG_RESTORE)==b->configured)return EG_INVALID;
    if(slots[i].state!=EG_GRANT_ACTIVE){
        if(!reserve_book(i))return EG_BUSY;
        provisional=(int)i;
    }
    if(action!=EG_CREATE){
        size_t cap=sizeof(page_t)+capacity(i)*sizeof(eg_record_t),n=cap;
        page_t *p=malloc(cap);
        if(!p)return rollback(EG_BUSY);
        int rc=eg_lock.io(i+(action==EG_RESTORE?4:0),false,p,&n);
        if(!rc && (n<sizeof(*p) || n>cap))rc=EG_IO;
        if(!rc)memcpy(job.keys[0].salt,p->salt,16);
        eg_wipe(p,cap);free(p);
        if(rc)return rollback(rc);
    }
    if((action==EG_CREATE || action==EG_ROTATE) &&
       !random_bytes(job.keys[action==EG_ROTATE].salt,16))return rollback(EG_IO);
    job.book=i;job.action=action;job.epoch=eg_lock.epoch;
    strcpy(job.phrase[0],phrase);
    if(action==EG_ROTATE)strcpy(job.phrase[1],next);
    atomic_store(&state,WORKING);
    if(spawn_worker())return EG_OK;
    clear_job();return rollback(EG_BUSY);
}

bool eg_auth_poll(uint64_t now,int *result){
    int phase=atomic_load(&state);
    if(phase==IDLE){*result=EG_DENIED;return true;}
    if(phase!=READY)return false;
    if(!job.ok)*result=EG_IO;
    else if(job.epoch!=eg_lock.epoch)*result=EG_DENIED;
    else if(job.action==EG_ROTATE)
        *result=change_book(job.book,job.phrase[0],job.phrase[1],now,job.keys);
    else *result=open_book(job.book,job.phrase[0],now,job.action==EG_CREATE,
                           job.action==EG_RESTORE,job.keys);
    if(*result)rollback(*result);
    else provisional=-1;
    clear_job();
    return true;
}
