#include "eg_tools.h"
#ifdef EG_WORK_MONITOR
#include "eg_pressure.h"
#endif
#if defined(EG_CPU_SLICE_US) || defined(EG_LIMIT_TOOLS_MAX)
#include "eg_workload.h"
#endif

#if UINTPTR_MAX == UINT32_MAX
#ifdef EG_TOOL_MEMBERS
_Static_assert(sizeof(eg_tools_t) <= 96 + sizeof(eg_resource_pool_t) + 2*sizeof(eg_resource_grant_t),
               "tool accounting must fit two slots");
#else
_Static_assert(sizeof(eg_tools_t) <= 96, "tool runtime must remain compact");
#endif
_Static_assert(sizeof(eg_tool_descriptor_t) <= 24, "tool descriptor must remain compact");
_Static_assert(sizeof(eg_tool_slot_t) <= 40, "tool slot must remain compact");
#endif

static bool mutable(const eg_tools_t *m)
{
    return m && m->initialized && !m->busy && !m->closing &&
           !(m->binding && m->binding->events && m->binding->events->dispatching);
}
static bool active(const eg_tool_slot_t *s)
{
    return s && (s->state==EG_TOOL_STARTING || s->state==EG_TOOL_RUNNING || s->state==EG_TOOL_STOPPING);
}
static bool run_allowed(const eg_tools_t *m, const eg_tool_slot_t *s)
{
    return (m->capabilities->ready & EG_CAP_TOOLS) &&
           !(s->tool->required & ~s->tool->may_be_inactive & ~m->capabilities->ready) &&
           (!m->binding->enabled || m->binding->enabled(m->binding->context,s->tool->id));
}
static bool retained(const eg_tool_slot_t *s)
{
    return s && s->state==EG_TOOL_CLEANUP_FAILED;
}
static eg_tool_slot_t *slot(eg_tools_t *m, bool background)
{
    return background ? (m->binding ? m->binding->background : NULL) : &m->foreground;
}
static uint8_t owner(const eg_tools_t *m, bool background)
{
    return m->binding ? (background ? m->binding->background_owner : m->binding->foreground_owner) : EG_RESOURCE_NO_OWNER;
}
static bool clock_ok(const eg_tools_t *m, uint64_t now)
{
    return now != EG_TOOL_NO_DEADLINE && now >= m->last_now;
}

static bool valid_schema(const eg_tool_ops_t *ops)
{
    bool end=false;
    for (unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i) {
        uint8_t t=ops->argument_types[i];
        if (t==EG_TOOL_VALUE_NONE) end=true;
        else if (end || t>EG_TOOL_VALUE_TEXT) return false;
    }
    return true;
}

static bool valid_arguments(const eg_tool_ops_t *ops, const eg_tool_request_t *r)
{
    if (r->argument_count>EG_TOOL_ARG_LIMIT || (r->argument_count && !r->arguments)) return false;
    for (unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i) {
        const uint8_t type=ops->argument_types[i];
        if (i>=r->argument_count) { if (type) return false; continue; }
        const eg_tool_argument_t *a=&r->arguments[i];
        if (!type || a->type!=type) return false;
        if (type==EG_TOOL_VALUE_BOOL && a->value.number>1) return false;
        if (type==EG_TOOL_VALUE_TEXT) {
            if (!a->value.text) return false;
            unsigned n=0;
            while (n<=EG_TOOL_TEXT_LIMIT && a->value.text[n]) {
                unsigned char c=(unsigned char)a->value.text[n++];
                if (c<32 || c>126) return false;
            }
            if (n>EG_TOOL_TEXT_LIMIT) return false;
        }
    }
    return true;
}

bool eg_tools_init(eg_tools_t *m, const eg_tool_descriptor_t *catalog,
                   size_t count, eg_capabilities_t *caps)
{
    if (!m || m->initialized || !caps || !(caps->compiled & EG_CAP_TOOLS) ||
        (caps->ready & EG_CAP_TOOLS) || count > EG_TOOL_LIMIT || (count && !catalog))
        return false;
    for (size_t i = 0; i < count; ++i) {
        const eg_tool_descriptor_t *d = &catalog[i];
        if (!d->id || !d->name || !d->name[0] ||
            d->category >= EG_TOOL_CATEGORY_COUNT || (d->required & ~EG_CAP_KNOWN_MASK) ||
            (d->may_be_inactive & ~d->required) || (d->flags & ~EG_TOOL_BACKGROUND) ||
            (d->ops && (!d->ops->start || !d->ops->step || !d->ops->stop || !valid_schema(d->ops))) ||
            (!d->ops && (d->flags || d->context || d->may_be_inactive)))
            return false;
        for (size_t j = 0; j < i; ++j)
            if (catalog[j].id == d->id) return false;
    }
    if (!eg_capabilities_set_ready(caps, EG_CAP_TOOLS, true)) return false;
    *m = (eg_tools_t){.catalog=catalog, .capabilities=caps,
                      .count=(uint8_t)count, .initialized=true, .sequence=m->sequence};
    return true;
}

esp_err_t eg_tools_bind(eg_tools_t *m, const eg_tool_binding_t *b)
{
    if (!b || !b->admit || !b->retire || b->foreground_owner >= EG_RESOURCE_OWNER_LIMIT ||
        (b->background ? (b->background_owner >= EG_RESOURCE_OWNER_LIMIT ||
                          b->background_owner == b->foreground_owner)
                       : b->background_owner != EG_RESOURCE_NO_OWNER))
        return ESP_ERR_INVALID_ARG;
    if (!mutable(m) || m->binding || b->background == &m->foreground ||
        (b->events && b->events->dispatching) ||
        (b->background && (b->background->state != EG_TOOL_IDLE || b->background->tool ||
                          b->background->token || b->background->due_us || b->background->error ||
                          b->background->cleanup_error || b->background->result.type || b->background->result.value)))
        return ESP_ERR_INVALID_STATE;
    m->binding=b;
#ifdef EG_TOOL_MEMBERS
    m->lanes=(eg_resource_pool_t){.unit=EG_RESOURCE_COUNT,.capacity=b->background?2:1};
#endif
    return ESP_OK;
}

size_t eg_tools_count(const eg_tools_t *m)
{
    return m && m->initialized ? m->count : 0;
}

const eg_tool_descriptor_t *eg_tools_at(const eg_tools_t *m, size_t index)
{
    return index < eg_tools_count(m) ? &m->catalog[index] : NULL;
}

const eg_tool_descriptor_t *eg_tools_find(const eg_tools_t *m, uint16_t id)
{
    for (size_t i = 0; i < eg_tools_count(m); ++i)
        if (m->catalog[i].id == id) return &m->catalog[i];
    return NULL;
}

eg_tool_availability_t eg_tools_availability(const eg_tools_t *m, uint16_t id)
{
    if (!m || !m->initialized || m->closing || !(m->capabilities->ready & EG_CAP_TOOLS))
        return EG_TOOL_UNAVAILABLE;
    const eg_tool_descriptor_t *d = eg_tools_find(m, id);
    if (!d) return EG_TOOL_NOT_COMPILED;
    if(m->binding && m->binding->enabled && !m->binding->enabled(m->binding->context,id))return EG_TOOL_DISABLED;
    const eg_capabilities_t *c = m->capabilities;
    const uint32_t hardware = d->required & EG_CAP_HARDWARE_MASK;
    if (hardware & ~c->silicon) return EG_TOOL_UNSUPPORTED;
    if (hardware & ~c->board) return EG_TOOL_NOT_CONFIGURED;
    if (d->required & ~c->compiled) return EG_TOOL_MISSING_PROVIDER;
    if (d->required & ~c->ready) return EG_TOOL_INACTIVE;
    return EG_TOOL_READY;
}

static esp_err_t finish(eg_tools_t *m, bool bg, eg_tool_exit_t reason, esp_err_t error)
{
    eg_tool_slot_t *s=slot(m,bg);
    s->state=EG_TOOL_STOPPING;
    s->due_us=EG_TOOL_NO_DEADLINE;
    s->error=error;
    const uint8_t tag=owner(m,bg);
    esp_err_t cleanup=s->tool->ops->stop(s->tool->context,tag,reason);
    if (!cleanup) cleanup=m->binding->retire(m->binding->context,tag);
    if (m->binding->activity) m->binding->activity(m->binding->context);
#ifdef EG_TOOL_MEMBERS
    eg_resource_grant_t *grant=&m->lane[bg];
    if (eg_grant_finish(&m->lanes,grant,grant->token,!cleanup)!=EG_GRANT_OK && !cleanup)
        cleanup=ESP_ERR_INVALID_STATE;
#endif
#ifdef EG_WORK_MONITOR
    if(cleanup) eg_work_refused(EG_REFUSE_CLEANUP);
    else eg_work_lane(tag,false);
#endif
    s->cleanup_error=cleanup;
    s->state=cleanup ? EG_TOOL_CLEANUP_FAILED : reason==EG_TOOL_EXIT_ERROR ? EG_TOOL_FAILED :
             reason==EG_TOOL_EXIT_CANCEL ? EG_TOOL_CANCELLED : EG_TOOL_COMPLETED;
    return error ? error : cleanup;
}

static esp_err_t advance(eg_tools_t *m, bool bg, uint64_t now, const eg_tool_request_t *request)
{
    eg_tool_slot_t *s=slot(m,bg);
    eg_tool_next_t next={.due_us=EG_TOOL_NO_DEADLINE};
    const eg_tool_descriptor_t *d=s->tool;
    esp_err_t err=request ? d->ops->start(d->context,owner(m,bg),now,request->arguments,request->argument_count,&next)
                          : d->ops->step(d->context,owner(m,bg),now,&next);
    if (!err && (next.result.type>EG_TOOL_VALUE_U32 ||
        (next.result.type==EG_TOOL_VALUE_BOOL && next.result.value>1))) err=ESP_ERR_INVALID_ARG;
    if (!err && next.result.type) s->result=next.result;
    if (err) return finish(m,bg,EG_TOOL_EXIT_ERROR,err);
    if (next.complete) return finish(m,bg,EG_TOOL_EXIT_COMPLETE,ESP_OK);
    if (next.due_us<=now) {
        if (now>=EG_TOOL_NO_DEADLINE-EG_TOOL_MIN_STEP_US)
            return finish(m,bg,EG_TOOL_EXIT_ERROR,ESP_ERR_INVALID_STATE);
        next.due_us=now+EG_TOOL_MIN_STEP_US;
    }
    s->due_us=next.due_us;
    s->state=EG_TOOL_RUNNING;
    if (m->binding->activity) m->binding->activity(m->binding->context);
    return ESP_OK;
}

esp_err_t eg_tools_invoke(eg_tools_t *m, const eg_tool_request_t *request, uint64_t now, uint32_t *token)
{
    if (!token) return ESP_ERR_INVALID_ARG;
    *token=0;
    if (!request || !request->id) return ESP_ERR_INVALID_ARG;
    const uint16_t id=request->id;
    const bool bg=request->background;
    if (!mutable(m) || !m->binding || !clock_ok(m,now)) return ESP_ERR_INVALID_STATE;
    const eg_tool_descriptor_t *d=eg_tools_find(m,id);
    if (!d) return ESP_ERR_NOT_FOUND;
    if (!d->ops || (bg && !(d->flags&EG_TOOL_BACKGROUND))) return ESP_ERR_NOT_SUPPORTED;
    if (!valid_arguments(d->ops,request)) return ESP_ERR_INVALID_ARG;
    if (m->sequence==UINT32_MAX) return ESP_ERR_INVALID_STATE;
    eg_tool_slot_t *s=slot(m,bg), *other=slot(m,!bg);
    if (!s) return ESP_ERR_NOT_SUPPORTED;
#ifdef EG_LIMIT_TOOLS_MAX
    unsigned lanes = m->binding->background ? 2 : 1;
    uint64_t limit = eg_work_pressure() ? EG_LIMIT_TOOLS_MIN :
        EG_WORK_TARGET(TOOLS, lanes, EG_RESOURCE_COUNT);
    if (!limit || limit>lanes || ((active(other) || retained(other)) && limit < 2)) {
        eg_work_refused(EG_REFUSE_TOOLS);
        return ESP_ERR_NO_MEM;
    }
#ifdef EG_TOOL_MEMBERS
    /* One token-backed lane per tool. A failed cleanup retains its lane. */
    const eg_budget_rule_t *member=NULL;
    switch(id) {
#define EG_MATCH_TOOL(key,index) case key: member=&eg_budget_config[EG_POOL_QUEUE].rules[index]; break;
        EG_TOOL_MEMBERS(EG_MATCH_TOOL)
#undef EG_MATCH_TOOL
        default: break;
    }
    const eg_budget_rule_t *parent=&eg_budget_config[EG_POOL_QUEUE].rules[EG_TOOL_PARENT];
    eg_resource_bounds_t bounds={.unit=EG_RESOURCE_COUNT,.quantum=1,.minimum=1,.maximum=1,.target=1};
    if (member && (eg_budget_bounds(member,EG_RESOURCE_COUNT,limit,0,1,&bounds)!=EG_GRANT_OK ||
                   !bounds.target)) {
        eg_work_refused(EG_REFUSE_MEMBER);
        return ESP_ERR_NO_MEM;
    }
#endif
#endif
    if (active(s) || retained(s) ||
        ((active(other) || retained(other)) && other->tool==d))
        return ESP_ERR_INVALID_STATE;
    const eg_tool_availability_t available=eg_tools_availability(m,id);
    if (available!=EG_TOOL_READY && (available!=EG_TOOL_INACTIVE ||
        (d->required & ~d->may_be_inactive & ~m->capabilities->ready))) return ESP_ERR_INVALID_STATE;
#ifdef EG_TOOL_MEMBERS
    eg_resource_grant_t *grant=&m->lane[bg];
    eg_resource_subject_t subject={.owner=owner(m,bg),.operation=m->sequence+1,
        .category=parent->category,.member=member?member->member:0};
    if (eg_grant_reserve(&m->lanes,grant,subject,&bounds,1)!=EG_GRANT_OK)
        return ESP_ERR_NO_MEM;
    /* The backing is the already bound foreground or background slot. */
    if (eg_grant_confirm(&m->lanes,grant,grant->token,1)!=EG_GRANT_OK) {
        (void)eg_grant_finish(&m->lanes,grant,grant->token,true);
        return ESP_ERR_INVALID_STATE;
    }
#endif
    m->busy=true;
    esp_err_t err=m->binding->admit(m->binding->context,owner(m,bg));
#ifdef EG_TOOL_MEMBERS
    if (err) (void)eg_grant_finish(&m->lanes,grant,grant->token,true);
#endif
#ifdef EG_WORK_MONITOR
    if (err) eg_work_refused(EG_REFUSE_TOOLS);
    else eg_work_lane(owner(m,bg),true);
#endif
    if (!err) {
        m->last_now=now;
        *token=++m->sequence;
        *s=(eg_tool_slot_t){.tool=d,.state=EG_TOOL_STARTING,.due_us=EG_TOOL_NO_DEADLINE,.token=*token};
        err=advance(m,bg,now,request);
    }
    m->busy=false;
    return err;
}

esp_err_t eg_tools_start(eg_tools_t *m, uint16_t id, bool bg, uint64_t now)
{
    uint32_t token;
    return eg_tools_invoke(m,&(eg_tool_request_t){.id=id,.background=bg},now,&token);
}

static int active_index(eg_tools_t *m, uint16_t id)
{
    for (unsigned i=0;i<2;++i) {
        const eg_tool_slot_t *s=slot(m,i!=0);
        if (active(s) && s->tool->id==id) return (int)i;
    }
    return -1;
}

esp_err_t eg_tools_cancel(eg_tools_t *m, uint16_t id)
{
    if (!id) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    const int i=active_index(m,id);
    if (i<0) return ESP_ERR_NOT_FOUND;
    m->busy=true;
    const esp_err_t err=finish(m,i!=0,EG_TOOL_EXIT_CANCEL,ESP_OK);
    m->busy=false;
    return err;
}

esp_err_t eg_tools_wake(eg_tools_t *m, uint16_t id, uint64_t now)
{
    if (!id) return ESP_ERR_INVALID_ARG;
    if (!mutable(m) || !clock_ok(m,now)) return ESP_ERR_INVALID_STATE;
    const int i=active_index(m,id);
    if (i<0) return ESP_ERR_NOT_FOUND;
    eg_tool_slot_t *s=slot(m,i!=0);
    if (now<s->due_us) s->due_us=now;
    m->last_now=now;
    return ESP_OK;
}

esp_err_t eg_tools_pump(eg_tools_t *m, uint64_t now)
{
    if (!mutable(m) || !clock_ok(m,now)) return ESP_ERR_INVALID_STATE;
    m->last_now=now;
    m->busy=true;
    esp_err_t first=ESP_OK;
    unsigned start=0;
#ifdef EG_CPU_SLICE_US
    start=m->background_first;
    int64_t began=esp_timer_get_time();
    unsigned steps=0;
#endif
    for (unsigned pass=0;pass<2;++pass) {
        unsigned i=start ^ pass;
        eg_tool_slot_t *s=slot(m,i!=0);
        if (!active(s)) continue;
        esp_err_t err=ESP_OK;
        if (!run_allowed(m,s))
            err=finish(m,i!=0,EG_TOOL_EXIT_ERROR,ESP_ERR_INVALID_STATE);
        else if (s->due_us<=now) {
            err=advance(m,i!=0,now,NULL);
#ifdef EG_CPU_SLICE_US
            /* Alternate first service when either lane consumes the slice. */
            m->background_first = !i;
            if (++steps >= EG_CPU_MAX_BATCH || eg_slice_expired(began)) {
                if (!first) first=err;
                break;
            }
#endif
        }
        if (!first && err) first=err;
    }
    m->busy=false;
    return first;
}

uint64_t eg_tools_next_due(const eg_tools_t *m)
{
    if (!m || !m->initialized) return EG_TOOL_NO_DEADLINE;
    uint64_t due=active(&m->foreground) ? m->foreground.due_us : EG_TOOL_NO_DEADLINE;
    const eg_tool_slot_t *s=m->binding ? m->binding->background : NULL;
    if ((active(&m->foreground) && !run_allowed(m,&m->foreground)) ||
        (active(s) && !run_allowed(m,s))) return 0;
    if (active(s) && s->due_us<due) due=s->due_us;
    return due;
}

bool eg_tools_status(const eg_tools_t *m, bool bg, eg_tool_status_t *out)
{
    if (!out) return false;
    *out=(eg_tool_status_t){.due_us=EG_TOOL_NO_DEADLINE,.owner=EG_RESOURCE_NO_OWNER};
    if (!m || !m->initialized) return false;
    const eg_tool_slot_t *s=bg ? (m->binding ? m->binding->background : NULL) : &m->foreground;
    if (!s) return false;
    *out=(eg_tool_status_t){.due_us=active(s)?s->due_us:EG_TOOL_NO_DEADLINE,
        .error=s->error,.cleanup_error=s->cleanup_error,.id=s->tool?s->tool->id:EG_TOOL_NONE,
        .state=s->state,.owner=owner(m,bg),.token=s->token,.result=s->result};
    return true;
}

bool eg_tools_query(const eg_tools_t *m, uint32_t token, eg_tool_status_t *out)
{
    if (!out) return false;
    for (unsigned i=0;token && i<2;++i)
        if (eg_tools_status(m,i!=0,out) && out->token==token) return true;
    *out=(eg_tool_status_t){.due_us=EG_TOOL_NO_DEADLINE,.owner=EG_RESOURCE_NO_OWNER};
    return false;
}

esp_err_t eg_tools_cancel_run(eg_tools_t *m, uint32_t token)
{
    eg_tool_status_t status;
    if (!token) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!eg_tools_query(m,token,&status) || status.state!=EG_TOOL_RUNNING) return ESP_ERR_NOT_FOUND;
    return eg_tools_cancel(m,status.id);
}

esp_err_t eg_tools_wake_run(eg_tools_t *m, uint32_t token, uint64_t now)
{
    eg_tool_status_t status;
    if (!token) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!eg_tools_query(m,token,&status) || status.state!=EG_TOOL_RUNNING) return ESP_ERR_NOT_FOUND;
    return eg_tools_wake(m,status.id,now);
}

bool eg_tools_quiescent(const eg_tools_t *m)
{
    if (!m || !m->initialized || m->busy || m->closing) return false;
    const eg_tool_slot_t *b=m->binding ? m->binding->background : NULL;
    return !active(&m->foreground) && !retained(&m->foreground) && !active(b) && !retained(b);
}

bool eg_tools_shutdown(eg_tools_t *m)
{
    if (!m) return false;
    if (!m->initialized) return true;
    if (!mutable(m)) return false;
    m->closing=true;
    m->busy=true;
    bool ok=true;
    for (int i=1;i>=0;--i) {
        eg_tool_slot_t *s=slot(m,i!=0);
        if (active(s) && finish(m,i!=0,EG_TOOL_EXIT_CANCEL,ESP_OK)) ok=false;
        if (retained(s)) ok=false;
    }
    m->busy=false;
    if (!eg_capabilities_set_ready(m->capabilities,EG_CAP_TOOLS,false)) ok=false;
    if (ok) {
        if (m->binding && m->binding->background) *m->binding->background=(eg_tool_slot_t){0};
        *m=(eg_tools_t){.sequence=m->sequence};
    }
    return ok;
}
