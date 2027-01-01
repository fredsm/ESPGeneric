/* Callisto 38e51cb tool_policy.cpp and sdk/manager/manager.cpp, adapted to
 * fixed storage and cooperative ownership. MIT in simulator/CALLISTO-LICENSE.txt. */
#include "eg_managers.h"
#include <string.h>
#include <stddef.h>
#define BIT(n) (UINT32_C(1)<<(n))
#define FIELD(n) {offsetof(mg_state_t,n),sizeof(((mg_state_t *)0)->n)}
static const struct { uint16_t offset,size; } fields[]={
    FIELD(layout),FIELD(policy),FIELD(keys),FIELD(profiles),FIELD(package),
    FIELD(bundles),FIELD(display),FIELD(saving)
};
_Static_assert(sizeof(mg_layout_t)==86 && sizeof(mg_card_t)==96,"wire version");
_Static_assert(sizeof(mg_profiles_t)==294 && sizeof(mg_package_t)==192,"wire version");
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error Manager records require a little endian target
#endif
static void *field(mg_state_t *v,unsigned k){return (uint8_t *)v+fields[k].offset;}
static bool valid_name(const char *v,size_t n)
{
    for(size_t i=0;i<n;i++){
        if(!v[i])return i>0;
        if(v[i]<32 || v[i]>126)return false;
    }
    return false;
}
bool eg_manager_valid_layout(const mg_layout_t *l)
{
    if(!l || !l->count || l->count>3 || !memchr(l->screens,0,l->count) ||
       !memchr(l->screens,l->start,l->count) || l->list>1 || l->swap>1 || l->reverse>1 ||
       !eg_tool_prefs_valid((eg_tool_prefs_t){.columns=l->cols,.rows=l->rows}))return false;
    for(unsigned i=0;i<l->count;i++)
        if(l->screens[i]>2 || memchr(l->screens,l->screens[i],i))return false;
    for(unsigned i=0;i<MG_CONTROLS;i++)
        if(l->controls[i]>=MG_CONTROLS || memchr(l->controls,l->controls[i],i))return false;
    for(unsigned i=0;i<MG_ENTRIES;i++){
        const mg_entry_t *e=&l->order[i];
        if(e->flags>3 || e->reserved || (!e->id && e->flags))return false;
        for(unsigned j=0;j<i;j++)if(e->id && e->id==l->order[j].id)return false;
    }
    return true;
}
mg_entry_t *eg_manager_entry(mg_layout_t *l,uint16_t id,bool add)
{
    mg_entry_t *empty=NULL;
    if(!id)return NULL;
    for(unsigned i=0;i<MG_ENTRIES;i++){
        if(l->order[i].id==id)return &l->order[i];
        if(!l->order[i].id && !empty)empty=l->order+i;
    }
    if(!add || !empty)return NULL;
    empty->id=id;
    return empty;
}
static bool signed_card(const eg_managers_t *m,const mg_card_t *c)
{
    return m->io.verify && !memcmp(c->magic,"EGC1",4) && c->version &&
        (c->targets&m->io.target) && !(c->targets&~3) && c->handler==1 &&
        !c->permissions && valid_name(c->text,sizeof(c->text)) && m->io.verify(c);
}
static bool valid(const eg_managers_t *m,const mg_state_t *v,unsigned k)
{
    switch(k){
    case MG_LAYOUT:return eg_manager_valid_layout(&v->layout);
    case MG_KEYS:return v->keys.double_ms>=200 && v->keys.double_ms<=600 &&
        v->keys.short_action<=2 && v->keys.large<=1;
    case MG_POLICY:
        for(unsigned i=0;i<EG_TOOL_LIMIT;i++)
            for(unsigned j=0;j<i;j++)
                if(v->policy.disabled[i] && v->policy.disabled[i]==v->policy.disabled[j])return false;
        return true;
    case MG_PROFILES:
        for(unsigned i=0;i<MG_PROFILES_MAX;i++){
            const mg_profile_t *s=v->profiles.slot+i;
            if(!s->name[0])continue;
            if(!valid_name(s->name,sizeof(s->name)) || !eg_manager_valid_layout(&s->layout))return false;
            for(unsigned j=0;j<i;j++)if(!strcmp(s->name,v->profiles.slot[j].name))return false;
        }
        return true;
    case MG_PACKAGE:
        return (!v->package.active.version?!v->package.previous.version:signed_card(m,&v->package.active)) &&
            (!v->package.previous.version || signed_card(m,&v->package.previous));
    case MG_DISPLAY:return v->display.brightness<=100 && !v->display.reserved &&
        (!v->display.timeout || (v->display.timeout>=5 && v->display.timeout<=3600));
    case MG_POWER:return v->saving<=1;
    case MG_BUNDLES:return true;
    default:return false;
    }
}
void eg_managers_reset(eg_managers_t *m)
{
    unsigned k=m->scope;
    if(k>=MG_COUNT)return;
    memset(field(&m->draft,k),0,fields[k].size);
    if(k==MG_LAYOUT){
        m->draft.layout=(mg_layout_t){.screens={0,1,2},.count=3};
        for(unsigned i=0;i<MG_CONTROLS;i++)m->draft.layout.controls[i]=i;
    }
    if(k==MG_KEYS)m->draft.keys.double_ms=300;
    if(k==MG_DISPLAY)m->draft.display.brightness=100;
    if(k==MG_BUNDLES){
        m->draft.bundles=m->live.bundles;
        for(unsigned i=0;i<eg_addons_count(m->addons);i++)
            m->draft.bundles&=~BIT(eg_addons_at(m->addons,i)->id);
    }
}
/* Existing preferences keep their own codecs. This checksum detects damage
 * to new records. The package verifier separately authenticates signed data. */
static esp_err_t transfer(eg_managers_t *m,unsigned k,unsigned key,bool write,void *data)
{
    if(!m->io.store)return ESP_ERR_NOT_SUPPORTED;
    size_t n=fields[k].size;
    uint8_t buf[sizeof(mg_profiles_t)+8]={'E','M',1,(uint8_t)k};
    if(write && (m->pressure || (m->io.grant && !m->io.grant(k,n+8))))return ESP_ERR_NO_MEM;
    if(k>=MG_BUNDLES)return m->io.store(key,write,data,n);
    if(write)memcpy(buf+8,data,n);
    else{
        esp_err_t e=m->io.store(key,false,buf,n+8);
        if(e)return e;
        if(memcmp(buf,"EM\1",3) || buf[3]!=k)return ESP_ERR_INVALID_VERSION;
    }
    uint32_t sum=1;
    for(size_t i=8;i<n+8;i++)sum=sum*33u+buf[i];
    if(write){
        memcpy(buf+4,&sum,4);
        return m->io.store(key,true,buf,n+8);
    }
    if(memcmp(buf+4,&sum,4))return ESP_ERR_INVALID_CRC;
    memcpy(data,buf+8,n);
    return ESP_OK;
}
void eg_managers_init(eg_managers_t *m,eg_addons_t *a,mg_adapter_t io)
{
    memset(m,0,sizeof(*m));
    m->io=io;m->addons=a;m->revision=1;
    for(unsigned k=0;k<MG_COUNT;k++){
        m->scope=k;
        eg_managers_reset(m);
        if(k==MG_LAYOUT){
            m->draft.layout.cols=a->prefs->columns;
            m->draft.layout.rows=a->prefs->rows;
        }
        if(k==MG_BUNDLES)m->draft.bundles=a->prefs->disabled_addons;
        void *dst=field(&m->live,k),*src=field(&m->draft,k);
        memcpy(dst,src,fields[k].size);
        esp_err_t e=transfer(m,k,k,false,src);
        if(!e && valid(m,&m->draft,k))memcpy(dst,src,fields[k].size);
        else if(e!=ESP_ERR_NOT_FOUND)m->blocked|=BIT(k);
    }
    a->prefs->disabled_addons=m->live.bundles;
    m->draft=m->live;
}
void eg_managers_begin(eg_managers_t *m,unsigned k)
{
    if(k>=MG_COUNT)return;
    m->live.bundles=m->addons->prefs->disabled_addons;
    m->scope=k;m->draft=m->live;m->expected=m->revision;
    m->editing=true;m->confirm=0;m->message=NULL;
}
void eg_managers_cancel(eg_managers_t *m)
{
    if(m->preview && m->io.apply)m->io.apply(m->scope,&m->live);
    m->editing=false;m->preview=false;m->confirm=0;m->message=NULL;
    m->draft=m->live;
}
bool eg_managers_disabled(const mg_policy_t *p,uint16_t id)
{
    for(unsigned i=0;i<EG_TOOL_LIMIT;i++)if(p->disabled[i]==id)return true;
    return false;
}
bool eg_managers_allowed(const eg_managers_t *m,uint16_t id)
{
    return m && id && !(m->blocked&BIT(MG_POLICY)) &&
        !eg_managers_disabled(&m->live.policy,id) && eg_addons_tool_enabled(m->addons,id);
}
bool eg_manager_busy(const eg_managers_t *m,uint16_t id)
{
    for(int i=0;i<2;i++){
        eg_tool_status_t s;
        if(eg_tools_status(m->addons->tools,i!=0,&s) && (!id || s.id==id) &&
           (s.state==EG_TOOL_STARTING || s.state==EG_TOOL_RUNNING ||
            s.state==EG_TOOL_STOPPING || s.state==EG_TOOL_CLEANUP_FAILED))return true;
    }
    return false;
}
bool eg_managers_toggle(eg_managers_t *m,uint16_t id)
{
    if(!m->editing || m->scope!=MG_POLICY || !eg_tools_find(m->addons->tools,id))return false;
    uint16_t *slot=NULL;
    for(unsigned i=0;i<EG_TOOL_LIMIT;i++){
        uint16_t *p=m->draft.policy.disabled+i;
        if(*p==id){*p=0;return true;}
        if(!*p && !slot)slot=p;
    }
    if(slot)*slot=id;
    return slot!=NULL;
}
static bool admitted(const eg_managers_t *m,unsigned k)
{
    if(k==MG_BUNDLES){
        uint32_t diff=m->draft.bundles^m->live.bundles;
        for(size_t i=0;i<eg_addons_count(m->addons);i++){
            const eg_addon_descriptor_t *d=eg_addons_at(m->addons,i);
            diff&=~BIT(d->id);
            if(!(m->draft.bundles&BIT(d->id)))continue;
            for(unsigned j=0;j<d->count;j++)if(eg_manager_busy(m,d->tools[j]))return false;
        }
        if(diff)return false;
    }
    if(k==MG_POLICY)for(unsigned i=0;i<EG_TOOL_LIMIT;i++){
        uint16_t id=m->draft.policy.disabled[i];
        if(id && !eg_managers_disabled(&m->live.policy,id) &&
           (!eg_tools_find(m->addons->tools,id) || eg_manager_busy(m,id)))return false;
    }
    return true;
}
esp_err_t eg_managers_commit(eg_managers_t *m,uint32_t expected,bool persist)
{
    unsigned k=m->scope;
    eg_tools_t *tools=m->addons->tools;
    if(!m->editing || k>=MG_COUNT || k==MG_PACKAGE || m->expected!=expected ||
       (tools->binding && tools->binding->events && tools->binding->events->dispatching) ||
       m->revision!=expected || m->live.bundles!=m->addons->prefs->disabled_addons ||
       tools->busy || tools->closing || !admitted(m,k))return ESP_ERR_INVALID_STATE;
    if(!valid(m,&m->draft,k))return ESP_ERR_INVALID_ARG;
    if((persist || k==MG_POLICY || k==MG_BUNDLES) && (m->blocked&BIT(k)))return ESP_ERR_INVALID_STATE;
    void *src=field(&m->draft,k);
    bool service=k==MG_DISPLAY || k==MG_POWER;
    if(service && (!m->io.apply || m->io.apply(k,&m->draft)))return ESP_ERR_NOT_SUPPORTED;
    if(persist){
        esp_err_t e=transfer(m,k,k,true,src);
        if(e){
            if(service)m->io.apply(k,&m->live);
            return e;
        }
    }
    memcpy(field(&m->live,k),src,fields[k].size);
    if(k==MG_BUNDLES)m->addons->prefs->disabled_addons=m->live.bundles;
    m->revision++;m->editing=false;m->preview=false;
    return ESP_OK;
}
esp_err_t eg_managers_transfer(eg_managers_t *m,bool write)
{
    if(!m->editing || m->scope!=MG_LAYOUT)return ESP_ERR_INVALID_STATE;
    if(write && !eg_manager_valid_layout(&m->draft.layout))return ESP_ERR_INVALID_ARG;
    mg_layout_t l=m->draft.layout;
    esp_err_t e=transfer(m,MG_LAYOUT,MG_EXPORT,write,&l);
    if(e || !eg_manager_valid_layout(&l))return e?e:ESP_ERR_INVALID_ARG;
    if(!write)m->draft.layout=l;
    return ESP_OK;
}
esp_err_t eg_managers_inspect(eg_managers_t *m)
{
    memset(&m->inspected,0,sizeof(m->inspected));
    if(!m->io.candidate || !m->io.candidate(&m->inspected) || !signed_card(m,&m->inspected)){
        memset(&m->inspected,0,sizeof(m->inspected));
        return ESP_ERR_NOT_SUPPORTED;
    }
    return ESP_OK;
}
esp_err_t eg_managers_package(eg_managers_t *m,unsigned action)
{
    if(m->editing || m->blocked&BIT(MG_PACKAGE) || eg_manager_busy(m,0) ||
       m->expected!=m->revision)return ESP_ERR_INVALID_STATE;
    mg_package_t p=m->live.package;
    if(action==MG_INSTALL){
        if(!signed_card(m,&m->inspected) || m->inspected.version<=p.active.version)return ESP_ERR_INVALID_ARG;
        p.previous=p.active;p.active=m->inspected;
    }else if(action==MG_ROLLBACK && p.previous.version && signed_card(m,&p.previous)){
        mg_card_t tmp=p.active;p.active=p.previous;p.previous=tmp;
    }else if(action==MG_REMOVE && p.active.version)memset(&p,0,sizeof(p));
    else return ESP_ERR_INVALID_ARG;
    esp_err_t e=transfer(m,MG_PACKAGE,MG_PACKAGE,true,&p);
    if(!e){m->live.package=p;m->revision++;}
    return e;
}
