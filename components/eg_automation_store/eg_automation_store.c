#include "eg_automation_store.h"
#include "eg_config_automation_blob.h"
#include <string.h>

_Static_assert(EG_AUTOMATION_STORE_MAX<=1024,"automation record budget");
_Static_assert(sizeof(eg_automation_store_t)<=16,"automation store resident budget");
_Static_assert(EG_TOOL_ARG_LIMIT==2&&EG_TOOL_TEXT_LIMIT==48&&EG_AUTOMATION_NAME_MAX==23,"wire schema v1");

static uint16_t get16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t crc(const uint8_t *p,size_t n)
{
    uint32_t v=UINT32_MAX;
    for(size_t i=0;i<n;++i){
        if(i>=8&&i<12)continue;
        v^=p[i];
        for(unsigned j=0;j<8;++j)v=(v>>1)^((v&1)?UINT32_C(0xedb88320):0);
    }
    return ~v;
}
static eg_config_status_t header(const uint8_t *p,size_t n)
{
    if(n<4||p[0]!='E'||p[1]!='A'||p[2]!='U')return EG_CONFIG_INVALID;
    if(p[3]!=EG_AUTOMATION_STORE_SCHEMA)return EG_CONFIG_UNSUPPORTED;
    if(n<EG_AUTOMATION_STORE_HEADER||p[4]>1||p[5]>EG_AUTOMATION_LIMIT||p[6]||p[7]||
        n!=EG_AUTOMATION_STORE_HEADER+(size_t)p[5]*EG_AUTOMATION_STORE_RULE||
        get32(p+8)!=crc(p,n))return EG_CONFIG_INVALID;
    return EG_CONFIG_LOADED;
}
static void encode_rule(const eg_automation_rule_t *r,uint8_t *p)
{
    memset(p,0,EG_AUTOMATION_STORE_RULE);
    put16(p,r->id);put16(p+2,r->tool_id);put16(p+4,r->timeout_s);put16(p+6,r->utc_minute);
    p[8]=r->trigger;p[9]=r->enabled;p[10]=r->argument_count;p[11]=r->weekdays;
    p[12]=r->event_type;p[13]=r->event_source;p[14]=r->event_detail;p[15]=r->event_op;
    put32(p+16,r->initial_delay_s);put32(p+20,r->interval_s);
    put32(p+24,r->required_ready);put32(p+28,(uint32_t)r->event_value);
    for(unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i){
        p[32+5*i]=r->arguments[i].type;put32(p+33+5*i,r->arguments[i].value);
        if(r->arguments[i].type==EG_TOOL_VALUE_TEXT){
            const size_t offset=r->arguments[i].value;
            memcpy(p+66+offset,r->text+offset,strlen(r->text+offset)+1);
        }
    }
    memcpy(p+42,r->name,strlen(r->name)+1);
}
static void decode_rule(const uint8_t *p,eg_automation_rule_t *r)
{
    *r=(eg_automation_rule_t){.id=get16(p),.tool_id=get16(p+2),.timeout_s=get16(p+4),.utc_minute=get16(p+6),
        .trigger=p[8],.enabled=p[9],.argument_count=p[10],.weekdays=p[11],
        .event_type=p[12],.event_source=p[13],.event_detail=p[14],.event_op=p[15],
        .initial_delay_s=get32(p+16),.interval_s=get32(p+20),.required_ready=get32(p+24)};
    /* Explicit two's-complement signed wire conversion without an
     * implementation-defined unsigned-to-signed narrowing conversion. */
    uint32_t v=get32(p+28);
    r->event_value=v<=INT32_MAX?(int32_t)v:(int32_t)(-1-(int32_t)(UINT32_MAX-v));
    for(unsigned i=0;i<EG_TOOL_ARG_LIMIT;++i){
        r->arguments[i].type=p[32+5*i];r->arguments[i].value=get32(p+33+5*i);
    }
    memcpy(r->name,p+42,sizeof(r->name));memcpy(r->text,p+66,sizeof(r->text));
}
static bool owner_ok(const eg_automation_t *m,const eg_config_state_t *core)
{
    return m&&m->initialized&&!m->quarantined&&m->active==EG_AUTOMATION_NONE&&m->tools&&m->tools->initialized&&m->caps&&
        (m->caps->ready&(EG_CAP_TOOLS|EG_CAP_AUTOMATION))==(EG_CAP_TOOLS|EG_CAP_AUTOMATION)&&
        !m->tools->busy&&!m->tools->closing&&!(m->events&&m->events->dispatching)&&
        core&&!eg_config_safe_requested(core);
}
static void fail(eg_automation_store_t *s,eg_config_status_t status,esp_err_t e)
{*s=(eg_automation_store_t){.status=(uint8_t)status,.checked=true,.error=e};}

void eg_automation_store_load(eg_automation_store_t *s,eg_automation_t *m,const eg_config_state_t *core)
{
    if(!s)return;
    fail(s,EG_CONFIG_UNAVAILABLE,ESP_ERR_INVALID_STATE);
    if(!owner_ok(m,core)||m->count||m->started||m->enabled)return;
    uint8_t wire[EG_AUTOMATION_STORE_MAX];size_t size=sizeof(wire);
    int32_t e=0;
    eg_config_status_t status=eg_config_automation_blob_read(wire,&size,&e);
    if(status==EG_CONFIG_LOADED)status=header(wire,size);
    if(status!=EG_CONFIG_LOADED){fail(s,status,e);return;}
    uint16_t previous=0;
    for(unsigned i=0;i<wire[5];++i){
        const uint8_t *p=wire+EG_AUTOMATION_STORE_HEADER+i*EG_AUTOMATION_STORE_RULE;
        eg_automation_rule_t r;decode_rule(p,&r);
        if(r.id<=previous){e=ESP_ERR_INVALID_ARG;goto rollback;}
        e=eg_automation_put(m,&r);if(e)goto rollback;
        uint8_t canonical[EG_AUTOMATION_STORE_RULE];encode_rule(&r,canonical);
        if(memcmp(p,canonical,sizeof(canonical))){e=ESP_ERR_INVALID_ARG;goto rollback;}
        previous=r.id;
    }
    e=eg_automation_set_enabled(m,wire[4]!=0);if(e)goto rollback;
    *s=(eg_automation_store_t){.status=EG_CONFIG_LOADED,.checked=true,.checksum=get32(wire+8),.size=(uint16_t)size};
    return;
rollback:
    (void)eg_automation_set_enabled(m,false);
    while(eg_automation_count(m)){
        eg_automation_rule_t r;
        if(!eg_automation_at(m,0,&r)||eg_automation_remove(m,r.id))break;
    }
    fail(s,e==ESP_ERR_NO_MEM||e==ESP_ERR_NOT_SUPPORTED?EG_CONFIG_UNAVAILABLE:EG_CONFIG_INVALID,e);
}

/* Stable ID order, no duplicate catalog or shadow record. Compare each
 * canonical rule before overwriting the one temporary read buffer. */
static bool encode(const eg_automation_t *m,uint8_t *wire,size_t old_size,size_t *size)
{
    uint16_t ids[EG_AUTOMATION_LIMIT];eg_automation_rule_t r;
    const size_t count=eg_automation_count(m);
    *size=EG_AUTOMATION_STORE_HEADER+count*EG_AUTOMATION_STORE_RULE;
    bool changed=old_size!=*size;
    if(!changed)changed=wire[4]!=(uint8_t)m->enabled||wire[5]!=count;
    for(size_t i=0;i<count;++i){
        (void)eg_automation_at(m,i,&r);
        size_t j=i;while(j&&ids[j-1]>r.id){ids[j]=ids[j-1];--j;}ids[j]=r.id;
    }
    for(size_t i=0;i<count;++i){
        (void)eg_automation_read(m,ids[i],&r);
        uint8_t next[EG_AUTOMATION_STORE_RULE];encode_rule(&r,next);
        uint8_t *p=wire+EG_AUTOMATION_STORE_HEADER+i*EG_AUTOMATION_STORE_RULE;
        if(!changed&&memcmp(p,next,sizeof(next)))changed=true;
        memcpy(p,next,sizeof(next));
    }
    wire[0]='E';wire[1]='A';wire[2]='U';wire[3]=EG_AUTOMATION_STORE_SCHEMA;
    wire[4]=(uint8_t)m->enabled;wire[5]=(uint8_t)count;wire[6]=wire[7]=0;
    put32(wire+8,crc(wire,*size));
    return changed;
}
eg_config_save_result_t eg_automation_store_save(eg_automation_store_t *s,const eg_automation_t *m,const eg_config_state_t *core)
{
    if(!s||!s->checked||!owner_ok(m,core)||(s->status!=EG_CONFIG_DEFAULTS&&s->status!=EG_CONFIG_LOADED))
        return EG_SAVE_BLOCKED;
    uint8_t wire[EG_AUTOMATION_STORE_MAX];size_t old=sizeof(wire);int32_t e=0;
    eg_config_status_t status=eg_config_automation_blob_read(wire,&old,&e);
    if(status==EG_CONFIG_LOADED)status=header(wire,old);
    if(status!=s->status||(status==EG_CONFIG_LOADED&&(old!=s->size||get32(wire+8)!=s->checksum))){
        fail(s,status==EG_CONFIG_UNAVAILABLE?status:EG_CONFIG_INVALID,e?e:ESP_ERR_INVALID_STATE);
        return status==EG_CONFIG_UNAVAILABLE?EG_SAVE_IO:EG_SAVE_BLOCKED;
    }
    if(status==EG_CONFIG_DEFAULTS&&!m->count&&!m->enabled)return EG_SAVE_UNCHANGED;
    size_t size;
    if(!encode(m,wire,old,&size))return EG_SAVE_UNCHANGED;
    e=eg_config_automation_blob_write(wire,size);
    if(e){fail(s,EG_CONFIG_UNAVAILABLE,e);return EG_SAVE_IO;}
    *s=(eg_automation_store_t){.status=EG_CONFIG_LOADED,.checked=true,.checksum=get32(wire+8),.size=(uint16_t)size};
    return EG_SAVE_OK;
}
