#include "eg_resource_contract.h"
#include <assert.h>
#include <stdio.h>

static const eg_resource_subject_t tool = {.operation=1, .category=3, .member=8, .owner=0};
static const eg_resource_bounds_t bytes = {
    .minimum=256, .target=512, .maximum=1024, .required=200, .quantum=16, .unit=EG_RESOURCE_BYTES
};

static void test_workspace(void)
{
    eg_resource_pool_t pool = {.capacity=1024, .unit=EG_RESOURCE_BYTES};
    eg_resource_grant_t a={0}, b={0};
    eg_resource_subject_t peer=tool;
    peer.member++;
    assert(eg_grant_reserve(&pool,&a,tool,&bytes,768)==EG_GRANT_OK);
    eg_grant_token_t old=a.token;
    assert(pool.committed==768 && !pool.observed);
    assert(eg_grant_reserve(&pool,&a,peer,&bytes,256)==EG_GRANT_BUSY);
    assert(eg_grant_confirm(&pool,&a,old,128)==EG_GRANT_INVALID);
    assert(eg_grant_confirm(&pool,&a,old,257)==EG_GRANT_INVALID);
    assert(eg_grant_confirm(&pool,&a,old,784)==EG_GRANT_INVALID);
    assert(eg_grant_confirm(&pool,&a,old,512)==EG_GRANT_OK);
    assert(eg_grant_confirm(&pool,&a,old,512)==EG_GRANT_BUSY);
    assert(eg_grant_reserve(&pool,&b,peer,&bytes,512)==EG_GRANT_UNAVAILABLE);
    assert(b.state==EG_GRANT_EMPTY && pool.sequence==1 && pool.committed==768 && pool.observed==512);
    assert(eg_grant_reserve(&pool,&b,peer,&bytes,256)==EG_GRANT_OK);
    assert(eg_grant_finish(&pool,&b,old,true)==EG_GRANT_STALE);
    /* Native allocation failed after reservation. Retain capacity until rollback. */
    assert(eg_grant_finish(&pool,&b,b.token,false)==EG_GRANT_RETAINED);
    assert(eg_grant_confirm(&pool,&b,b.token,256)==EG_GRANT_BUSY);
    assert(pool.committed==1024 && pool.observed==512);
    assert(eg_grant_finish(&pool,&b,b.token,true)==EG_GRANT_OK);
    assert(eg_grant_finish(&pool,&a,old,false)==EG_GRANT_RETAINED);
    assert(eg_grant_finish(&pool,&a,old,false)==EG_GRANT_RETAINED);
    assert(a.state==EG_GRANT_UNCERTAIN && pool.committed==768 && pool.observed==512);
    assert(eg_grant_finish(&pool,&a,old,true)==EG_GRANT_OK);
    assert(eg_grant_finish(&pool,&a,old,true)==EG_GRANT_STALE);
    assert(eg_grant_reserve(&pool,&a,tool,&bytes,1024)==EG_GRANT_OK);
    assert(eg_grant_finish(&pool,&a,old,true)==EG_GRANT_STALE);
    assert(eg_grant_finish(&pool,&a,a.token,true)==EG_GRANT_OK);
    assert(!pool.committed && !pool.observed);
}

static void test_identity(void)
{
    eg_resource_pool_t pool={.unit=EG_RESOURCE_COUNT, .capacity=2};
    eg_resource_bounds_t count={.unit=EG_RESOURCE_COUNT, .minimum=1, .target=1, .maximum=2, .quantum=1};
    eg_resource_grant_t a={0}, b={0};
    eg_resource_subject_t direct={.owner=EG_RESOURCE_OWNER_LIMIT-1, .category=1, .operation=2};
    assert(eg_grant_reserve(&pool,&a,direct,&count,1)==EG_GRANT_OK);
    assert(eg_grant_reserve(&pool,&b,direct,&count,1)==EG_GRANT_OK);
    eg_resource_pool_t other=pool;
    eg_resource_grant_t copy=a;
    assert(eg_grant_finish(&other,&a,a.token,true)==EG_GRANT_STALE);
    assert(eg_grant_finish(&pool,&copy,a.token,true)==EG_GRANT_STALE);
    eg_grant_token_t wrong=a.token;
    wrong.subject.owner--;
    assert(eg_grant_confirm(&pool,&a,wrong,1)==EG_GRANT_STALE);
    wrong=a.token; wrong.subject.category++;
    assert(eg_grant_finish(&pool,&a,wrong,true)==EG_GRANT_STALE);
    wrong=a.token; wrong.subject.member++;
    assert(eg_grant_finish(&pool,&a,wrong,true)==EG_GRANT_STALE);
    wrong=a.token; wrong.subject.operation++;
    assert(eg_grant_finish(&pool,&a,wrong,true)==EG_GRANT_STALE);
    assert(eg_grant_confirm(&pool,&a,a.token,1)==EG_GRANT_OK);
    assert(eg_grant_confirm(&pool,&b,b.token,1)==EG_GRANT_OK);
    assert(pool.committed==2 && pool.observed==2);
    assert(eg_grant_finish(&pool,&a,a.token,true)==EG_GRANT_OK);
    assert(eg_grant_finish(&pool,&b,b.token,true)==EG_GRANT_OK);
    assert(!pool.committed && !pool.observed);
}

static void test_limits(void)
{
    eg_resource_pool_t pool={.unit=EG_RESOURCE_BYTES, .capacity=UINT64_MAX};
    eg_resource_grant_t a={0}, b={0};
    eg_resource_bounds_t bad=bytes;
    bad.required=257;
    assert(eg_grant_reserve(&pool,&a,tool,&bad,512)==EG_GRANT_INVALID);
    bad=bytes; bad.quantum=0;
    assert(eg_grant_reserve(&pool,&a,tool,&bad,512)==EG_GRANT_INVALID);
    bad=bytes; bad.target=2048;
    assert(eg_grant_reserve(&pool,&a,tool,&bad,512)==EG_GRANT_INVALID);
    bad=bytes; bad.target=240;
    assert(eg_grant_reserve(&pool,&a,tool,&bad,512)==EG_GRANT_INVALID);
    bad=bytes; bad.unit=EG_RESOURCE_COUNT;
    assert(eg_grant_reserve(&pool,&a,tool,&bad,512)==EG_GRANT_INVALID);
    for (unsigned u=EG_RESOURCE_TIME; u<=EG_RESOURCE_EXCLUSIVE; ++u) {
        pool.unit=bad.unit=(eg_resource_class_t)u;
        assert(eg_grant_reserve(&pool,&a,tool,&bad,512)==EG_GRANT_INVALID);
    }
    pool.unit=EG_RESOURCE_BYTES;
    eg_resource_subject_t invalid=tool;
    invalid.owner=EG_RESOURCE_OWNER_LIMIT;
    assert(eg_grant_reserve(&pool,&a,invalid,&bytes,256)==EG_GRANT_INVALID);
    invalid=tool; invalid.operation=0;
    assert(eg_grant_reserve(&pool,&a,invalid,&bytes,256)==EG_GRANT_INVALID);
    invalid=tool; invalid.category=0;
    assert(eg_grant_reserve(&pool,&a,invalid,&bytes,256)==EG_GRANT_INVALID);
    const unsigned invalid_sizes[]={0,240,511,1040};
    for (unsigned i=0;i<4;i++)
        assert(eg_grant_reserve(&pool,&a,tool,&bytes,invalid_sizes[i])==EG_GRANT_INVALID);
    assert(!pool.sequence && !pool.committed && a.state==EG_GRANT_EMPTY);
    eg_resource_bounds_t full={.unit=EG_RESOURCE_BYTES,.maximum=UINT64_MAX,.quantum=1};
    assert(eg_grant_reserve(&pool,&a,tool,&full,UINT64_MAX)==EG_GRANT_OK);
    assert(eg_grant_reserve(&pool,&b,tool,&full,1)==EG_GRANT_UNAVAILABLE);
    assert(eg_grant_confirm(&pool,&a,a.token,UINT64_MAX)==EG_GRANT_OK);
    assert(eg_grant_finish(&pool,&a,a.token,true)==EG_GRANT_OK);
    pool.sequence=UINT32_MAX;
    assert(eg_grant_reserve(&pool,&a,tool,&full,1)==EG_GRANT_EXHAUSTED);
    assert(!pool.committed && !pool.observed);
}

static void test_combined_failure(void)
{
    eg_resources_t registry;
    eg_resource_policy_t policy={.gpio=1};
    eg_resources_init(&registry,&policy);
    eg_resource_key_t pin={EG_RESOURCE_GPIO,0};
    eg_resource_pool_t pool={.unit=EG_RESOURCE_BYTES,.capacity=512};
    eg_resource_grant_t first={0}, second={0};
    assert(eg_resources_claim(&registry,tool.owner,&pin,1));
    assert(eg_grant_reserve(&pool,&first,tool,&bytes,512)==EG_GRANT_OK);
    assert(eg_grant_confirm(&pool,&first,first.token,512)==EG_GRANT_OK);
    assert(eg_grant_reserve(&pool,&second,tool,&bytes,256)==EG_GRANT_UNAVAILABLE);
    assert(eg_grant_finish(&pool,&first,first.token,false)==EG_GRANT_RETAINED);
    assert(!eg_resources_claim(&registry,1,&pin,1) && pool.committed==512);
    assert(eg_grant_finish(&pool,&first,first.token,true)==EG_GRANT_OK);
    assert(eg_resources_release(&registry,tool.owner,&pin,1));
    assert(!registry.count && !pool.committed && !pool.observed);
}

static void test_window(void)
{
    uint64_t budget=42;
    eg_resource_window_t w={.start_us=10,.deadline_us=100,.quantum_us=40};
    assert(eg_resource_window_budget(&w,9,&budget)==EG_GRANT_UNAVAILABLE && !budget);
    assert(eg_resource_window_budget(&w,10,&budget)==EG_GRANT_OK && budget==40);
    assert(eg_resource_window_budget(&w,99,&budget)==EG_GRANT_OK && budget==1);
    assert(eg_resource_window_budget(&w,100,&budget)==EG_GRANT_UNAVAILABLE && !budget);
    w.deadline_us=UINT64_MAX;
    assert(eg_resource_window_budget(&w,UINT64_MAX-2,&budget)==EG_GRANT_OK && budget==2);
    w.quantum_us=0;
    assert(eg_resource_window_budget(&w,10,&budget)==EG_GRANT_INVALID && !budget);
    w.quantum_us=1; w.deadline_us=w.start_us;
    assert(eg_resource_window_budget(&w,10,&budget)==EG_GRANT_INVALID && !budget);
}

int main(void)
{
    test_workspace();
    test_identity();
    test_limits();
    test_combined_failure();
    test_window();
    puts("Resource contracts passed");
    return 0;
}
