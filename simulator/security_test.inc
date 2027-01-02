/* Synthetic byte streams only. None of these values or unsealed records
 * enter the diagnostic output or capture bundle. */
#include "eg_panel_vault.h"
static bool panel_enabled19(unsigned role){return role==EG_PANEL;}
static bool available18=true;
static unsigned uses18;
static bool enabled18(unsigned consumer){return available18 && consumer==EG_MAPS;}
static bool consume18(const char *user,const char *value){
    uses18++;
    return !strcmp(user,"fixture") && !strcmp(value,"only-synthetic");
}
static void security_contracts(void){
    assert(!persist && !eg_lock.locked && !eg_lock.book[0].configured);
    assert(eg_unlock(0,"1234",0,true)==EG_INVALID);
    assert(!eg_auth_start(0,EG_CREATE,"851940",NULL,0));
    assert(eg_auth_start(0,EG_CREATE,"851940",NULL,0)==EG_BUSY);
    eg_lock_all();
    double until=clock_us()+10000000;
    while(eg_auth_pending()){assert(clock_us()<until);yield_auth();}
    assert(!eg_private_committed() && !private_fake[0].n);
    assert(eg_private_limit(0)>eg_private_limit(1) && !eg_private_committed());
    assert(!eg_unlock(0,"851940",0,true));
    assert(eg_private_committed()==eg_private_limit(0));
    eg_record_t first={.name="first"},second={.name="second"};
    assert(!eg_record_save(0,0,&first) && !eg_record_save(0,1,&second));
    write_fault=true;assert(eg_card_first(1)==EG_IO);write_fault=false;
    assert(!strcmp(eg_lock.book[0].rows[0].name,"first"));
    assert(!eg_card_first(1) && !strcmp(eg_lock.book[0].rows[0].name,"second"));
    assert(!eg_unlock(1,"sample master phrase",0,true));
    eg_record_t r={.kind=3,.grant=EG_MAPS,.name="sample",.user="fixture",.value="only-synthetic",.origin="https://maps.invalid"};
    assert(!eg_record_save(1,0,&r));
    assert(eg_record_save(1,1,&r)==EG_INVALID);
    eg_book_t *b=&eg_lock.book[1];
    eg_use_t req={b->rows[0].id,eg_lock.epoch,EG_MAPS,"https://maps.invalid",enabled18,consume18};
    assert(eg_vault_use(&req) && uses18==1);
    req.origin="https://maps.invalid.test";assert(!eg_vault_use(&req));
    req.origin=r.origin;available18=false;assert(!eg_vault_use(&req));available18=true;
    req.consumer=EG_PANEL;assert(!eg_vault_use(&req));req.consumer=EG_MAPS;
    eg_record_t panel_record=r;
    panel_record.kind=1;panel_record.grant=EG_PANEL;
    strcpy(panel_record.name,"panel");
    strcpy(panel_record.origin,"https://panel.invalid");
    assert(!eg_record_save(1,1,&panel_record));
    uint32_t panel_id=b->rows[1].id;
    assert(eg_panel_vault_use(panel_id,eg_lock.epoch,panel_record.origin,panel_enabled19,consume18));
    assert(!eg_panel_vault_use(panel_id,eg_lock.epoch,"https://panel.invalid.test",panel_enabled19,consume18));
    assert(!eg_panel_vault_use(panel_id,eg_lock.epoch,panel_record.origin,enabled18,consume18));
    assert(!eg_panel_vault_use(panel_id,eg_lock.epoch-1,panel_record.origin,panel_enabled19,consume18));
    assert(!eg_record_delete(1,1));
    req.epoch=eg_lock.epoch;
    write_fault=true;
    assert(eg_record_delete(1,0)==EG_IO && b->count==1);
    r.grant=0;
    assert(eg_record_save(1,0,&r)==EG_IO && b->rows[0].grant==EG_MAPS);
    write_fault=false;
    assert(!eg_record_save(1,0,&r));
    assert(!eg_vault_use(&req));req.epoch=eg_lock.epoch;assert(!eg_vault_use(&req));
    r.grant=EG_MAPS;assert(!eg_record_save(1,0,&r));
    assert(!eg_auth_start(1,EG_ROTATE,"sample master phrase","new synthetic phrase",0));
    int result;
    while(!eg_auth_poll(0,&result)){assert(clock_us()<until);yield_auth();}
    assert(!result && !b->open);
    assert(!eg_unlock(1,"new synthetic phrase",0,false));
    assert(!eg_change(1,"new synthetic phrase","sample master phrase",0));
    assert(!eg_unlock(1,"sample master phrase",0,false));
    assert(!eg_book_backup(1));
    write_fault=true;assert(eg_book_backup(1)==EG_IO);write_fault=false;
    eg_permit();
    assert(!b->open && eg_lock.permitted && !eg_vault_use(&req));
    req.epoch=eg_lock.epoch;assert(eg_vault_use(&req));
    for(unsigned i=0;i<10000;i++){
        available18=(i%3)!=0;
        assert(eg_vault_use(&req)==available18);
    }
    available18=true;
    assert(eg_lock.audit[(eg_lock.audit_next+7)%8]==EG_MAPS);
    eg_lock_all();assert(eg_lock.locked && !b->rows && !eg_vault_use(&req));
    assert(eg_unlock(1,"sample master phrase",0,false)==EG_DENIED);
    for(unsigned i=0;i<3;i++)assert(eg_unlock(0,"999991",0,false)==EG_AUTH);
    eg_lock_init(private_io,245760);
    assert(eg_unlock(0,"851940",100,false)==EG_BUSY);
    assert(!eg_unlock(0,"851940",2000000,false));
    assert(!eg_unlock(1,"sample master phrase",2000000,false));
    assert(!eg_change(1,"sample master phrase","another sample phrase",2000000));
    assert(eg_unlock(1,"sample master phrase",2000000,false)==EG_AUTH);
    assert(!eg_unlock(1,"another sample phrase",2000000,false));
    assert(eg_book_restore(1,"sample master phrase",2000000)==EG_INVALID);
    eg_lock_all();private_fake[1].data[52]^=1;
    assert(!eg_unlock(0,"851940",3000000,false));
    assert(eg_unlock(1,"another sample phrase",3000000,false)==EG_AUTH && !b->rows);
    private_fake[1].n=0;eg_lock_init(private_io,245760);
    assert(!eg_unlock(0,"851940",3000000,false));
    assert(eg_book_restore(1,"invalid phrase",3000000)==EG_AUTH);
    write_fault=true;
    assert(eg_book_restore(1,"sample master phrase",3000000)==EG_IO);
    assert(!b->open && !private_fake[1].n);
    write_fault=false;
    assert(!eg_book_restore(1,"sample master phrase",3000000));
    assert(b->count==1 && !strcmp(b->rows[0].value,r.value));
    assert(!eg_record_delete(1,0) && !b->count);
    eg_lock_all();
    assert(!eg_private_committed());
    eg_lock_init(private_io,64);
    assert(eg_unlock(0,"851940",4000000,false)==EG_BUSY && eg_lock.locked);
    memset(private_fake,0,sizeof private_fake);
    eg_lock_init(private_io,245760);
    puts("Private storage, grants=10000, expiry, retry, rotation and authenticated restore passed");
}
