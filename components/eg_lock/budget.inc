/* The private category has two independent grants. Each book has room for
 * retained records, a candidate, authenticated serialization and scratch. */
#include "eg_resource_budget.h"
static eg_resource_pool_t pool;
static eg_resource_bounds_t bounds[2];
static eg_resource_grant_t slots[2];
static const eg_budget_rule_t defaults[]={
    {"private",16384,262144,1,0,20,0,false},
    {"idwallet",8192,196608,1,1,60,0,false},
    {"vault",8192,131072,1,2,40,0,false}
};
static void configure(unsigned available,const eg_budget_table_t *table){
    const eg_budget_rule_t *rules[]={defaults,defaults+1,defaults+2};
    bool inside=false;
    for(size_t k=0;table && k<table->count;k++){
        const eg_budget_rule_t *r=table->rules+k;
        if(!r->member){
            inside=!strcmp(r->name,"private");
            if(inside)rules[0]=r;
        }else if(inside){
            if(!strcmp(r->name,"idwallet"))rules[1]=r;
            if(!strcmp(r->name,"vault"))rules[2]=r;
        }
    }
    eg_resource_bounds_t parent={0};
    memset(bounds,0,sizeof bounds);
    pool=(eg_resource_pool_t){.unit=EG_RESOURCE_BYTES};
    if(eg_budget_bounds(rules[0],pool.unit,available,0,1,&parent) || parent.minimum>available)return;
    pool.capacity=parent.target>available?available:parent.target;
    for(unsigned i=0;i<2;i++){
        eg_resource_bounds_t child;
        if(!eg_budget_bounds(rules[i+1],pool.unit,pool.capacity,8192,1,&child) &&
           child.minimum<=pool.capacity){
            if(child.target>pool.capacity)child.target=pool.capacity;
            bounds[i]=child;
        }
    }
}
unsigned eg_private_limit(unsigned i){return i>1?0:(unsigned)bounds[i].target;}
unsigned eg_private_committed(void){return (unsigned)pool.committed;}
static void release_book(unsigned i){
    if(slots[i].state!=EG_GRANT_EMPTY)
        (void)eg_grant_finish(&pool,slots+i,slots[i].token,true);
}
static bool reserve_book(unsigned i){
    eg_resource_grant_t *g=slots+i;
    if(g->state==EG_GRANT_ACTIVE)return !eg_grant_check(&pool,g,g->token);
    unsigned amount=eg_private_limit(i);
    eg_resource_subject_t owner={.operation=eg_lock.epoch,.category=1,.member=i?12:13};
    if(!amount || eg_grant_reserve(&pool,g,owner,bounds+i,amount))return false;
    if(!eg_grant_confirm(&pool,g,g->token,amount))return true;
    release_book(i);return false;
}
