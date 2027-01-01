#include <assert.h>
#include "eg_resource_budget.h"

#define RULE(c,m,lo,pct,hi,pri) {"test",lo,hi,c,m,pct,pri,false}
#define WANT(n) {.demand=n, .operation=1}
#define N(a) (sizeof(a)/sizeof(*(a)))
#define TABLE(a) {a,N(a),EG_RESOURCE_BYTES}

static void bounds(void)
{
    const uint64_t examples[][4] = {
        {2048,1024,512,128}, {8192,4096,1024,409}, {32768,8192,2048,512}
    };
    eg_budget_rule_t rules[] = {
        RULE(1,0,512,50,8192,0), RULE(1,1,512,25,2048,0), RULE(1,2,128,10,512,0)
    };
    for (size_t i=0; i<N(examples); ++i) {
        eg_resource_bounds_t b;
        for (size_t j=0; j<N(rules); ++j) {
            assert(eg_budget_bounds(&rules[j],EG_RESOURCE_COUNT,examples[i][j!=0],0,1,&b)==EG_GRANT_OK);
            assert(b.target==examples[i][j+1]);
        }
    }
    eg_budget_rule_t r = RULE(1,0,1,100,UINT64_MAX,0);
    eg_resource_bounds_t b;
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,UINT64_MAX,0,1,&b)==EG_GRANT_OK);
    assert(b.target==UINT64_MAX);
    r.preferred_percent=99;
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,UINT64_MAX,0,1,&b)==EG_GRANT_OK);
    assert(b.target==UINT64_C(18262276632972456098));
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,0,17,16,&b)==EG_GRANT_OK);
    assert(b.minimum==32 && b.target==32 && b.maximum==UINT64_MAX-15);
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,0,UINT64_MAX,16,&b)==EG_GRANT_INVALID);
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,0,0,0,&b)==EG_GRANT_INVALID);
    assert(eg_budget_bounds(&r,EG_RESOURCE_TIME,0,0,1,&b)==EG_GRANT_INVALID);
    r.preferred_percent=101;
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,0,0,1,&b)==EG_GRANT_INVALID);
    r.preferred_percent=0;
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,1024,0,8,&b)==EG_GRANT_OK && b.target==8);
    r.minimum=r.maximum=0;
    assert(eg_budget_bounds(&r,EG_RESOURCE_BYTES,100,0,1,&b)==EG_GRANT_OK && !b.target);
}

static void compete(unsigned first)
{
    eg_budget_rule_t rules[]={RULE(1,0,20,80,96,0),RULE(1,1,10,50,90,0),RULE(1,2,10,50,90,0)};
    eg_budget_table_t t=TABLE(rules);
    eg_resource_pool_t pool={.capacity=100,.unit=EG_RESOURCE_BYTES};
    eg_budget_row_t a[3]={{0},WANT(0),WANT(0)};
    unsigned second=3-first;
    a[first].demand=90;
    assert(eg_budget_admit(&pool,100,1,&t,a,3)==EG_GRANT_OK && pool.committed==90);
    eg_grant_token_t token=a[first].grant.token;
    assert(eg_grant_confirm(&pool,&a[first].grant,token,90)==EG_GRANT_OK);
    a[second].demand=90;
    assert(eg_budget_admit(&pool,10,1,&t,a,3)==EG_GRANT_BUSY);
    assert(a[1].proposed==48 && a[2].proposed==48 && a[0].used==96);
    assert(a[second].grant.state==EG_GRANT_EMPTY && pool.observed==90 && pool.committed==90);
    assert(a[first].bounds.target==40 && a[0].bounds.target==80);
    assert(eg_grant_finish(&pool,&a[first].grant,token,false)==EG_GRANT_RETAINED);
    assert(eg_budget_admit(&pool,10,1,&t,a,3)==EG_GRANT_UNAVAILABLE);
    assert(eg_grant_finish(&pool,&a[first].grant,token,true)==EG_GRANT_OK);
    assert(eg_budget_admit(&pool,100,1,&t,a,3)==EG_GRANT_OK);
    assert(a[first].grant.amount==48 && a[second].grant.amount==48 && pool.committed==96);
    assert(eg_grant_finish(&pool,&a[first].grant,token,true)==EG_GRANT_STALE);
    for (int i=1;i<=2;++i)
        assert(eg_grant_finish(&pool,&a[i].grant,a[i].grant.token,true)==EG_GRANT_OK);
    assert(!pool.committed && !pool.observed);
}

static void priorities(void)
{
    eg_budget_rule_t rules[]={RULE(1,0,20,50,100,0),RULE(1,1,10,100,100,1),
                              RULE(2,0,0,50,100,0),RULE(2,1,10,100,100,0)};
    eg_budget_table_t t=TABLE(rules);
    eg_resource_pool_t p={.capacity=100,.unit=EG_RESOURCE_BYTES};
    eg_budget_row_t a[]={{0},WANT(100),{0},WANT(100)};
    assert(eg_budget_admit(&p,29,1,&t,a,4)==EG_GRANT_UNAVAILABLE && !p.committed);
    assert(eg_budget_admit(&p,70,1,&t,a,4)==EG_GRANT_OK);
    assert(a[1].proposed==50 && a[3].proposed==20); /* ordinary before high priority borrowing */
    for (int i=1;i<=3;i+=2)
        assert(eg_grant_finish(&p,&a[i].grant,a[i].grant.token,true)==EG_GRANT_OK);
    a[0].demand=60;
    a[0].required=13;
    a[0].operation=2;
    p.sequence=UINT32_MAX-2;
    assert(eg_budget_admit(&p,100,4,&t,a,4)==EG_GRANT_EXHAUSTED && !p.committed);
    assert(a[0].proposed==16 && a[1].proposed==36 && a[0].used==52 && a[3].proposed==48);
    p.sequence=0;
    assert(eg_budget_admit(&p,100,4,&t,a,4)==EG_GRANT_OK && p.committed==100);
    assert(a[0].grant.minimum==16);
}

static void cutoffs(void)
{
    eg_budget_rule_t rules[]={RULE(1,0,512,50,8192,0),RULE(1,1,512,25,2048,0),
                              RULE(1,2,128,10,512,0)};
    eg_budget_table_t t=TABLE(rules);
    t.unit=EG_RESOURCE_COUNT;
    eg_resource_pool_t p={.capacity=8192,.unit=EG_RESOURCE_COUNT};
    eg_budget_row_t a[]={{0},WANT(2048),WANT(512)};
    assert(eg_budget_admit(&p,600,1,&t,a,3)==EG_GRANT_UNAVAILABLE && !p.committed);
    assert(eg_budget_admit(&p,0,1,&t,a,3)==EG_GRANT_UNAVAILABLE);
    rules[2].mandatory=true;
    a[2].demand=0;
    assert(eg_budget_admit(&p,8192,1,&t,a,3)==EG_GRANT_UNAVAILABLE);
    a[2].demand=512;
    assert(eg_budget_admit(&p,640,1,&t,a,3)==EG_GRANT_OK && p.committed==640);
    assert(a[1].grant.amount==512 && a[2].grant.amount==128 && a[2].bounds.target==409);
    a[1].operation=4;
    assert(eg_budget_admit(&p,0,1,&t,a,3)==EG_GRANT_STALE);
}

static void fair_shares(void)
{
    eg_budget_rule_t rules[]={RULE(1,0,0,100,UINT64_MAX,0),RULE(1,1,0,100,UINT64_MAX,0),
                              RULE(1,2,0,100,UINT64_MAX,0)};
    eg_budget_table_t t=TABLE(rules);
    for (unsigned i=0;i<=1024;++i) {
        const uint64_t size=i==1024 ? UINT64_MAX : i;
        const uint64_t q=1+(i%8);
        const uint64_t units=size/q;
        eg_resource_pool_t p={.capacity=size,.unit=EG_RESOURCE_BYTES};
        eg_budget_row_t a[]={{0},WANT(UINT64_MAX),WANT(UINT64_MAX)};
        assert(eg_budget_admit(&p,size,q,&t,a,3)==EG_GRANT_OK);
        assert(p.committed==units*q && a[0].used==p.committed);
        assert(a[1].grant.amount==(units/2+units%2)*q && a[2].grant.amount==units/2*q);
    }
}

int main(void)
{
    bounds();
    fair_shares();
    compete(1);
    compete(2);
    priorities();
    cutoffs();
    return 0;
}
