#include "eg_resource_budget.h"

static uint64_t lesser(uint64_t a, uint64_t b) { return a < b ? a : b; }
static uint64_t greater(uint64_t a, uint64_t b) { return a > b ? a : b; }

eg_grant_result_t eg_budget_bounds(const eg_budget_rule_t *rule, eg_resource_class_t unit,
    uint64_t base, uint64_t required, uint64_t quantum, eg_resource_bounds_t *out)
{
    if (!rule || !out || !quantum || rule->preferred_percent > 100 ||
        (unit != EG_RESOURCE_BYTES && unit != EG_RESOURCE_COUNT)) return EG_GRANT_INVALID;
    const uint64_t hi = rule->maximum - rule->maximum % quantum;
    uint64_t lo = greater(rule->minimum, required);
    if (lo > hi) return EG_GRANT_INVALID;
    if (lo % quantum) lo += quantum - lo % quantum; /* hi is aligned and >= lo */
    const uint64_t pct = rule->preferred_percent;
    const uint64_t raw = (base / 100) * pct + ((base % 100) * pct) / 100;
    *out = (eg_resource_bounds_t){
        .minimum = lo, .maximum = hi, .required = required, .quantum = quantum, .unit = unit,
        .target = lesser(hi, greater(lo, raw - raw % quantum))
    };
    return EG_GRANT_OK;
}

typedef struct {
    const eg_budget_rule_t *rules;
    eg_budget_row_t *rows;
    uint64_t quantum;
} plan_t;

static uint64_t room(const plan_t *p, size_t i, bool borrow)
{
    const eg_budget_row_t *r = &p->rows[i];
    const eg_budget_row_t *parent = &p->rows[r->parent];
    if (r->grant.state == EG_GRANT_PENDING || r->grant.state == EG_GRANT_UNCERTAIN) return 0;
    uint64_t limit = borrow ? r->bounds.maximum : r->bounds.target;
    uint64_t cap = borrow ? parent->bounds.maximum : parent->bounds.target;
    limit = lesser(limit, r->demand);
    if (parent->used >= cap || r->proposed >= limit) return 0;
    return lesser(limit - r->proposed, cap - parent->used) / p->quantum;
}

/* Progressive filling in whole quanta. Jump to the next binding limit so a
 * large byte pool never requires a loop per byte. Ties use stable rule order. */
static uint64_t distribute(const plan_t *p, size_t begin, size_t end, uint64_t free, bool borrow)
{
    while (free >= p->quantum) {
        int priority = -1;
        for (size_t i = begin; i < end; ++i)
            if (p->rules[i].priority > priority && room(p, i, borrow))
                priority = p->rules[i].priority;
        if (priority < 0) break;

        uint64_t step = UINT64_MAX;
        size_t eligible = 0;
        for (size_t c = begin; c < end;) {
            const eg_budget_row_t *parent = &p->rows[c];
            size_t peers = 0;
            do {
                uint64_t left = room(p, c, borrow);
                if (left && p->rules[c].priority == priority) {
                    step = lesser(step, left);
                    ++peers;
                }
                ++c;
            } while (c < end && p->rules[c].member);
            if (peers) {
                uint64_t cap = borrow ? parent->bounds.maximum : parent->bounds.target;
                step = lesser(step, (cap - parent->used) / p->quantum / peers);
                eligible += peers;
            }
        }
        step = greater(1, lesser(step, free / p->quantum / eligible));
        for (size_t i = begin; i < end && free >= p->quantum; ++i) {
            if (p->rules[i].priority != priority) continue;
            uint64_t amount = lesser(step, room(p, i, borrow)) * p->quantum;
            eg_budget_row_t *r = &p->rows[i];
            r->proposed += amount;
            p->rows[r->parent].used += amount;
            free -= amount;
        }
    }
    return free;
}

static eg_resource_subject_t subject(const eg_budget_rule_t *rule, const eg_budget_row_t *row)
{
    return (eg_resource_subject_t){.category = rule->category, .member = rule->member,
        .owner = row->owner, .operation = row->operation};
}

static bool matches(const eg_resource_pool_t *pool, const eg_budget_row_t *row,
                    const eg_budget_rule_t *rule, uint64_t quantum)
{
    const eg_resource_grant_t *g = &row->grant;
    const eg_grant_token_t *token = &g->token;
    return token->pool == pool && token->slot == g && token->sequence &&
        token->subject.category == rule->category && token->subject.member == rule->member &&
        token->subject.owner == row->owner && token->subject.operation == row->operation &&
        g->quantum == quantum && g->amount && g->amount % quantum == 0;
}

eg_grant_result_t eg_budget_exchange(eg_resource_pool_t *pool, uint64_t available,
    uint64_t quantum, const eg_budget_table_t *table, eg_budget_row_t *rows, size_t count,
    eg_budget_stage_t stage, void *context)
{
    if (!pool || !table || !table->rules || !rows || !count || count != table->count ||
        count > UINT16_MAX || !quantum || table->unit != pool->unit ||
        pool->observed > pool->committed || pool->committed > pool->capacity)
        return EG_GRANT_INVALID;
    const plan_t plan = {table->rules, rows, quantum};
    uint64_t free = pool->committed + lesser(available, pool->capacity - pool->committed);
    uint64_t existing = 0;
    size_t c = 0;
    for (size_t i = 0; i < count; ++i) {
        const eg_budget_rule_t *rule = &table->rules[i];
        eg_budget_row_t *r = &rows[i];
        if (!rule->member) {
            if (!rule->category || (i && rule->category <= table->rules[i-1].category))
                return EG_GRANT_INVALID;
            c = i;
        } else if (!i || rule->category != table->rules[c].category ||
                   rule->member <= table->rules[i-1].member ||
                   rule->maximum > table->rules[c].maximum) return EG_GRANT_INVALID;
        r->parent = c;
        r->used = 0;
        uint64_t base = i == c ? pool->capacity : rows[c].bounds.target;
        if (eg_budget_bounds(rule, pool->unit, base, r->required, quantum, &r->bounds) != EG_GRANT_OK ||
            (rule->mandatory && !rule->minimum)) return EG_GRANT_INVALID;
        if (!r->demand && (r->required || (rule->member && rule->mandatory)))
            return EG_GRANT_UNAVAILABLE;
        if (r->demand && (!r->operation || r->owner >= EG_RESOURCE_OWNER_LIMIT))
            return EG_GRANT_INVALID;
        /* Direct work contributes to the parent minimum, without paying it twice. */
        uint64_t floor = r->bounds.minimum;
        if (i == c) {
            floor = r->required;
            if (floor % quantum) floor += quantum - floor % quantum;
        }
        r->proposed = r->demand ? floor : 0;
        if (r->grant.state != EG_GRANT_EMPTY) {
            if (!matches(pool, r, rule, quantum) || r->grant.amount > pool->committed - existing)
                return EG_GRANT_STALE;
            existing += r->grant.amount;
            if (r->grant.state != EG_GRANT_ACTIVE) {
                if (r->grant.amount > r->demand || r->grant.amount < floor)
                    return EG_GRANT_RETAINED;
                r->proposed = r->grant.amount;
            } else if (r->demand) {
                r->proposed = greater(r->proposed, r->grant.minimum);
            }
        }
        if (r->proposed > r->demand || r->proposed > free ||
            r->proposed > rows[c].bounds.maximum - rows[c].used) return EG_GRANT_UNAVAILABLE;
        rows[c].used += r->proposed;
        free -= r->proposed;
    }
    if (existing != pool->committed) return EG_GRANT_STALE;

    for (c = 0; c < count;) {
        size_t end = c;
        bool active = table->rules[c].mandatory;
        do {
            active |= rows[end].demand != 0;
            ++end;
        } while (end < count && table->rules[end].member);
        if (active && rows[c].used < rows[c].bounds.minimum) {
            uint64_t need = rows[c].bounds.minimum - rows[c].used;
            if (need > free) return EG_GRANT_UNAVAILABLE;
            uint64_t left = distribute(&plan, c, end, need, false);
            if (distribute(&plan, c, end, left, true)) return EG_GRANT_UNAVAILABLE;
            free -= need;
        }
        c = end;
    }
    free = distribute(&plan, 0, count, free, false);
    distribute(&plan, 0, count, free, true);

    /* Preflight all retirements and issues before touching live tokens. */
    size_t issues = 0;
    for (size_t i = 0; i < count; ++i) {
        eg_budget_row_t *r = &rows[i];
        if (r->grant.state != EG_GRANT_EMPTY) {
            if (r->grant.amount == r->proposed) continue;
            if (!stage || r->grant.state != EG_GRANT_ACTIVE) return EG_GRANT_BUSY;
            if (eg_grant_check(pool, &r->grant, r->grant.token) != EG_GRANT_OK)
                return EG_GRANT_INVALID;
        }
        if (r->proposed) ++issues;
    }
    if (issues > UINT32_MAX - pool->sequence) return EG_GRANT_EXHAUSTED;
    if (stage) {
        eg_grant_result_t result = stage(context);
        if (result != EG_GRANT_OK) return result;
        for (size_t i = 0; i < count; ++i) {
            eg_budget_row_t *r = &rows[i];
            if (r->grant.state == EG_GRANT_ACTIVE && r->grant.amount != r->proposed)
                eg_grant_finish(pool, &r->grant, r->grant.token, true);
        }
    }
    for (size_t i = 0; i < count; ++i) {
        eg_budget_row_t *r = &rows[i];
        if (r->grant.state != EG_GRANT_EMPTY || !r->proposed) continue;
        eg_resource_bounds_t b = r->bounds;
        if (r->parent == i) {
            b.minimum = r->required;
            if (b.minimum % quantum) b.minimum += quantum - b.minimum % quantum;
        }
        eg_grant_result_t result = eg_grant_reserve(pool, &r->grant,
            subject(&table->rules[i], r), &b, r->proposed);
        if (result != EG_GRANT_OK) return result;
    }
    return EG_GRANT_OK;
}

eg_grant_result_t eg_budget_admit(eg_resource_pool_t *pool, uint64_t available,
    uint64_t quantum, const eg_budget_table_t *table, eg_budget_row_t *rows, size_t count)
{
    return eg_budget_exchange(pool, available, quantum, table, rows, count, NULL, NULL);
}
