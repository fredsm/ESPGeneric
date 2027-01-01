/* Cross-provider test. Only disposable encrypted records leave this process. */
#include "eg_lock.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned char data[6][4096];
static size_t lengths[6];
static int storage(unsigned i,bool write,void *buf,size_t *n){
    assert(i<6);
    if(write){
        assert(*n<=sizeof data[i]);
        memcpy(data[i],buf,*n);lengths[i]=*n;
    }else{
        if(!lengths[i])return EG_MISSING;
        if(buf){assert(*n>=lengths[i]);memcpy(buf,data[i],lengths[i]);}
        *n=lengths[i];
    }
    return EG_OK;
}
int main(int argc,char **argv){
    assert(argc==2);
    int step=atoi(argv[1]);
    const char *phrases[2]={"817304","synthetic fixture"};
    const char *rotated[2]={"624891","rotated fixture"};
    if(step){
        FILE *f=fopen("exchange.bin","rb");assert(f);
        for(unsigned i=0;i<2;i++){
            lengths[i]=1064;
            assert(fread(data[i],1,1064,f)==1064);
        }
        assert(fgetc(f)==EOF);fclose(f);
    }
    eg_lock_init(storage,245760);
#ifdef EG_PRIVATE_CONFIG
    assert(eg_lock.limit==36864 && eg_private_limit(1)==14745 && eg_private_limit(0)==22118);
#endif
    for(unsigned i=0;i<2;i++){
        const char *key=step==2?rotated[i]:phrases[i];
        if(step){
            data[i][60]^=1;
            assert(eg_unlock(i,key,0,false)==EG_AUTH);
            data[i][60]^=1;
        }
        assert(!eg_unlock(i,key,0,step==0));
        eg_record_t fixture={.name="Synthetic",.kind=1,.value="example",.private_card=1};
        fixture.preview[1][191]=177;
        if(!step)assert(!eg_record_save(i,0,&fixture));
        eg_book_t *b=eg_lock.book+i;
        assert(b->count==1 && b->rows[0].preview[1][191]==177 && b->rows[0].private_card &&
               !strcmp(b->rows[0].value,fixture.value));
        if(step==1)assert(!eg_change(i,key,rotated[i],0));
    }
    eg_lock_all();assert(!eg_private_committed());
    if(step<2){
        FILE *f=fopen("exchange.bin","wb");assert(f);
        for(unsigned i=0;i<2;i++)assert(lengths[i]==1064 && fwrite(data[i],1,1064,f)==1064);
        assert(!fclose(f));
    }
    return 0;
}
