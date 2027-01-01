#include <assert.h>
#include <string.h>
#include "eg_resource_budget.h"

int main(void)
{
    const eg_budget_table_t *t = &eg_budget_config[EG_POOL_PSRAM];
    assert(t->count == 3 && t->unit == EG_RESOURCE_BYTES);
    assert(!eg_budget_config[EG_POOL_INTERNAL].count);
    assert(!strcmp(t->rules[0].name, "diagnostics"));
    assert(!strcmp(t->rules[1].name, "serial-console"));
    assert(!strcmp(t->rules[2].name, "system-info"));

    const uint64_t capacity[] = {1024 * 1024, 8 * 1024 * 1024, 32 * 1024 * 1024};
    for (size_t i = 0; i < 3; ++i) {
        eg_resource_pool_t pool = {.capacity = capacity[i], .unit = t->unit};
        eg_budget_row_t rows[3] = {{0}, {.operation=1, .demand=32768},
                                       {.operation=2, .demand=98304}};
        assert(eg_budget_admit(&pool, 65536, 16, t, rows, 3) == EG_GRANT_OK);
        assert(rows[0].bounds.target == (i ? 131072 : 52416));
        assert(rows[1].bounds.target == (i ? 32768 : 13104));
        assert(rows[2].bounds.target == (i ? 65536 : 26208));
        assert(rows[0].used == pool.committed && pool.committed == 65536);
        for (size_t j = 1; j < 3; ++j) {
            eg_resource_grant_t *g = &rows[j].grant;
            assert(g->token.subject.category == 1 && g->token.subject.member == j);
            assert(eg_grant_confirm(&pool, g, g->token, g->amount) == EG_GRANT_OK);
            assert(eg_grant_finish(&pool, g, g->token, true) == EG_GRANT_OK);
        }
        assert(!pool.committed && !pool.observed);
    }
    return 0;
}
