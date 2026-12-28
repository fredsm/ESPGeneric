#include "eg_tool_console.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_tool_console_t)<=20, "serial session must remain compact");
#endif

static char *word(char **cursor)
{
    char *p=*cursor;
    while (*p==' ') ++p;
    if (!*p) { *cursor=p; return NULL; }
    char *end=p;
    while (*end && *end!=' ') ++end;
    if (*end) *end++=0;
    *cursor=end;
    return p;
}

static bool number(const char *p, uint32_t max, uint32_t *value)
{
    if (!p || !*p) return false;
    uint32_t n=0;
    for (;*p;++p) {
        if (*p<'0' || *p>'9') return false;
        uint32_t digit=(uint32_t)(*p-'0');
        if (digit>max || n>(max-digit)/10) return false;
        n=n*10+digit;
    }
    *value=n;
    return true;
}

static bool argument(char *p,uint8_t type,eg_tool_argument_t *out)
{
    if (!p) return false;
    out->type=type;
    if (type==EG_TOOL_VALUE_TEXT) { out->value.text=p; return true; }
    if (type==EG_TOOL_VALUE_I32) {
        bool negative=*p=='-';
        uint32_t magnitude;
        if (!number(p+negative,negative ? UINT32_C(2147483648) : INT32_MAX,&magnitude)) return false;
        out->value.signed_number=negative ? (magnitude==UINT32_C(2147483648) ? INT32_MIN : -(int32_t)magnitude) : (int32_t)magnitude;
        return true;
    }
    return number(p,type==EG_TOOL_VALUE_BOOL ? 1 : UINT32_MAX,&out->value.number);
}

static void report(const eg_tool_status_t *s)
{
    printf("run=%" PRIu32 " tool=%u state=%u error=%" PRId32 " cleanup=%" PRId32,
           s->token,(unsigned)s->id,(unsigned)s->state,(int32_t)s->error,(int32_t)s->cleanup_error);
    if (s->result.type==EG_TOOL_VALUE_I32) printf(" result=%" PRId32,(int32_t)s->result.value);
    else if (s->result.type) printf(" result=%" PRIu32,s->result.value);
    printf(" type=%u\n",(unsigned)s->result.type);
}

bool eg_tool_console_line(char *line,void *context)
{
    if (!line || !context) return false;
    char *cursor=line;
    char *verb=word(&cursor);
    if (!verb || (strcmp(verb,"tools") && strcmp(verb,"tool"))) return false;
    eg_tool_console_t *c=context;
    eg_tools_t *m=c->tools;
    if (!c->now || !m || !m->initialized || !m->binding || m->closing) { puts("Tools unavailable"); goto done; }
    char *action=word(&cursor);
    if (!strcmp(verb,"tools")) {
        if (action) goto invalid;
        printf("Tools: %u\n",(unsigned)eg_tools_count(m));
        for (size_t i=0;i<eg_tools_count(m);++i) {
            const eg_tool_descriptor_t *d=eg_tools_at(m,i);
            printf("%u %s availability=%u executable=%u bg=%u args=%u,%u\n",
                   (unsigned)d->id,d->name,(unsigned)eg_tools_availability(m,d->id),
                   (unsigned)(d->ops!=NULL),(unsigned)(d->flags&EG_TOOL_BACKGROUND),
                   d->ops?(unsigned)d->ops->argument_types[0]:0,
                   d->ops?(unsigned)d->ops->argument_types[1]:0);
        }
        goto done;
    }
    if (!action) goto invalid;
    char *id=word(&cursor);
    uint32_t n=0;
    eg_tool_status_t status;
    if (!strcmp(action,"status")) {
        if (!id) {
            for (unsigned i=0;i<2;++i) if (eg_tools_status(m,i!=0,&status)) report(&status);
        } else if (!number(id,UINT32_MAX,&n) || !n || word(&cursor)) goto invalid;
        else if (eg_tools_query(m,n,&status)) report(&status);
        else puts("Run not found");
        goto done;
    }
    if (!strcmp(action,"start") || !strcmp(action,"bg")) {
        if (!number(id,UINT16_MAX,&n) || !n) goto invalid;
        const eg_tool_descriptor_t *d=eg_tools_find(m,(uint16_t)n);
        if (!d || !d->ops) { puts("Tool not executable"); goto done; }
        eg_tool_argument_t args[EG_TOOL_ARG_LIMIT]={0};
        unsigned count=0;
        while (count<EG_TOOL_ARG_LIMIT && d->ops->argument_types[count]) {
            if (!argument(word(&cursor),d->ops->argument_types[count],&args[count])) goto invalid;
            ++count;
        }
        if (word(&cursor)) goto invalid;
        bool bg=!strcmp(action,"bg");
        uint32_t token;
        const esp_err_t error=eg_tools_invoke(m,&(eg_tool_request_t){.id=(uint16_t)n,.background=bg,
                    .arguments=args,.argument_count=(uint8_t)count},c->now(),&token);
        printf("invoke error=%" PRId32 " run=%" PRIu32 "\n",(int32_t)error,token);
        if (token) {
            c->owned[bg]=token;
            if (eg_tools_query(m,token,&status)) report(&status);
        }
        goto done;
    }
    if (!number(id,UINT32_MAX,&n) || !n || word(&cursor)) goto invalid;
    esp_err_t error;
    if (!strcmp(action,"cancel")) error=eg_tools_cancel_run(m,n);
    else if (!strcmp(action,"wake")) error=eg_tools_wake_run(m,n,c->now());
    else goto invalid;
    printf("error=%" PRId32 "\n",(int32_t)error);
    if (eg_tools_query(m,n,&status)) report(&status);
    goto done;
invalid:
    puts("Invalid tool command; type help");
done:
    fputs("> ",stdout);
    fflush(stdout);
    return true;
}

uint32_t eg_tool_console_wait(void *context)
{
    eg_tool_console_t *c=context;
    if (!c || !c->now || !c->tools || !c->tools->initialized || !c->tools->binding || c->tools->closing)
        return UINT32_MAX;
    if (c->events) eg_events_dispatch(c->events,EG_EVENT_CAPACITY);
    if (!eg_tools_quiescent(c->tools)) (void)eg_tools_pump(c->tools,c->now());
    if (c->events && c->events->count) return 1;
    uint64_t due=eg_tools_next_due(c->tools);
    if (due==EG_TOOL_NO_DEADLINE) return UINT32_MAX;
    uint64_t now=c->now();
    if (due<=now) return 1;
    uint64_t delta=due-now;
    uint64_t ms=delta/1000+(delta%1000!=0);
    return ms>=UINT32_MAX ? UINT32_MAX-1 : (uint32_t)ms;
}

int32_t eg_tool_console_close(void *context)
{
    eg_tool_console_t *c=context;
    if (!c) return ESP_ERR_INVALID_ARG;
    esp_err_t first=ESP_OK;
    for (int i=1;i>=0;--i) {
        eg_tool_status_t s;
        if (eg_tools_query(c->tools,c->owned[i],&s)) {
            esp_err_t err=s.state==EG_TOOL_RUNNING ? eg_tools_cancel_run(c->tools,s.token) : s.cleanup_error;
            if (!first && err) first=err;
        }
        c->owned[i]=0;
    }
    return first;
}
