#include "recovery_policy.h"
#include <assert.h>
#include <string.h>
int main(void)
{
    uint8_t m[148]={0},prior[148]={0},compat[32]={0};
    eg_rec_info_t info;uint16_t floor[3]={1,0,0},v[3];
    memcpy(m,"EGU1",4);m[4]=1;m[5]=2;m[6]=1;m[8]=128;m[12]=1;
    assert(eg_rec_parse(m,sizeof(m),compat,&info)&&info.bytes==128);
    assert(eg_rec_admit(m,&info,floor,NULL));
    memcpy(prior,m,sizeof(m));
    assert(eg_rec_admit(m,&info,floor,prior));
    m[52]=1;assert(!eg_rec_admit(m,&info,floor,prior));m[52]=0;
    m[12]=2;assert(eg_rec_parse(m,sizeof(m),compat,&info));
    assert(eg_rec_admit(m,&info,floor,prior));
    eg_rec_checkpoint_t cp;memcpy(cp.current,m,sizeof(m));memcpy(cp.previous,prior,sizeof(prior));
    assert(eg_rec_parse(prior,sizeof(prior),compat,&info));
    assert(eg_rec_restore_admit(prior,&info,floor,&cp,sizeof(cp)));
    assert(!eg_rec_restore_admit(prior,&info,floor,&cp,sizeof(prior)));
    prior[52]=1;assert(!eg_rec_restore_admit(prior,&info,floor,&cp,sizeof(cp)));prior[52]=0;
    assert(eg_rec_parse(m,sizeof(m),compat,&info));
    assert(!eg_rec_restore_admit(m,&info,floor,&cp,sizeof(cp)));
    m[12]=0;assert(eg_rec_parse(m,sizeof(m),compat,&info));
    assert(!eg_rec_admit(m,&info,floor,prior));
    m[12]=1;m[5]=1;assert(!eg_rec_parse(m,sizeof(m),compat,&info));m[5]=2;
    m[20]=1;assert(!eg_rec_parse(m,sizeof(m),compat,&info));m[20]=0;
    m[8]=0;m[10]=0x30;assert(eg_rec_parse(m,sizeof(m),compat,&info)&&info.bytes==0x300000);
    m[8]=16;assert(!eg_rec_parse(m,sizeof(m),compat,&info));
    m[8]=129;m[10]=0;assert(!eg_rec_parse(m,sizeof(m),compat,&info));
    assert(!eg_rec_parse(m,147,compat,&info));
    assert(eg_rec_version("65535.0.1",10,v)&&v[0]==65535);
    assert(!eg_rec_version("01.0.0",7,v));
    assert(!eg_rec_version("1.0.0",5,v));
    assert(!eg_rec_version("65536.0.0",10,v));
    return 0;
}
