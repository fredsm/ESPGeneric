/* Based on the exact grants in Callisto vault_requirements.h. */
#include "eg_vault.h"
#include <string.h>
void eg_permit(void){
    eg_book_t *b=&eg_lock.book[1];
    if(!b->open || eg_lock.locked)return;
    for(unsigned j=0;j<b->count;j++)if(!b->rows[j].grant)eg_wipe(b->rows+j,sizeof(eg_record_t));
    eg_wipe(b->key,sizeof b->key);
    b->open=false;eg_lock.permitted=true;eg_lock.epoch++;
}
static bool authorized(const eg_use_t *req){
    eg_book_t *b=&eg_lock.book[1];
    if(req && (b->open || eg_lock.permitted) && !eg_lock.locked && req->epoch==eg_lock.epoch &&
       req->consumer && req->consumer<=8 && !(req->consumer&(req->consumer-1)) &&
       req->enabled && req->enabled(req->consumer) && req->consume && req->origin && *req->origin){
        for(unsigned j=0;j<b->count;j++){
            const eg_record_t *r=b->rows+j;
            if(r->id==req->id && (r->grant&req->consumer) && !strcmp(r->origin,req->origin) &&
               r->value[0] && !strpbrk(r->value,"\r\n") &&
               r->kind==(req->consumer==EG_WIFI?2:req->consumer==EG_PANEL?1:3)){
                bool ok=req->consume(r->user,r->value);
                return ok && req->epoch==eg_lock.epoch && req->enabled(req->consumer);
            }
        }
    }
    return false;
}

bool eg_vault_use(const eg_use_t *req){
    bool ok=authorized(req);
    unsigned tool=req?req->consumer:0;
    if(tool>8 || (tool&(tool-1)))tool=0;
    eg_lock.audit[eg_lock.audit_next++%8]=(uint8_t)(tool | (ok?16:0));
    if(!ok)eg_lock.denied++;
    return ok;
}
