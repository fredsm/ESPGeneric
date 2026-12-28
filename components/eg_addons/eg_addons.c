#include "eg_addons.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_addons_t)<=16,"add-on manager budget");
#endif
static const eg_addon_descriptor_t *find(const eg_addons_t *m,uint8_t id)
{
    for(size_t i=0;i<eg_addons_count(m);i++)if(m->catalog[i].id==id)return &m->catalog[i];
    return NULL;
}
static bool member(const eg_addon_descriptor_t *d,uint16_t id)
{
    for(unsigned i=0;i<d->count;i++)if(d->tools[i]==id)return true;
    return false;
}
esp_err_t eg_addons_init(eg_addons_t *m,eg_tools_t *tools,eg_tool_prefs_t *prefs,
    const eg_addon_descriptor_t *catalog,size_t count)
{
    if(!m || !tools || !prefs || !eg_tool_prefs_valid(*prefs) || count>EG_ADDON_LIMIT ||
       (count && !catalog))return ESP_ERR_INVALID_ARG;
    if(m->initialized || !tools->initialized || tools->binding || tools->busy || tools->closing)
        return ESP_ERR_INVALID_STATE;
    size_t total=0;
    for(size_t i=0;i<count;i++){
        const eg_addon_descriptor_t *d=&catalog[i];
        if(d->id>=EG_ADDON_LIMIT || !d->name || !d->name[0] || !d->tools || !d->count ||
           d->count>EG_TOOL_LIMIT-total)return ESP_ERR_INVALID_ARG;
        total+=d->count;
        for(size_t j=0;j<i;j++)if(catalog[j].id==d->id)return ESP_ERR_INVALID_ARG;
        for(unsigned j=0;j<d->count;j++){
            if(!eg_tools_find(tools,d->tools[j]))return ESP_ERR_INVALID_ARG;
            for(unsigned k=0;k<j;k++)if(d->tools[k]==d->tools[j])return ESP_ERR_INVALID_ARG;
            for(size_t k=0;k<i;k++)if(member(&catalog[k],d->tools[j]))return ESP_ERR_INVALID_ARG;
        }
    }
    *m=(eg_addons_t){.catalog=catalog,.tools=tools,.prefs=prefs,.count=(uint8_t)count,.initialized=true};
    return ESP_OK;
}
size_t eg_addons_count(const eg_addons_t *m){return m && m->initialized?m->count:0;}
const eg_addon_descriptor_t *eg_addons_at(const eg_addons_t *m,size_t i)
{return i<eg_addons_count(m)?&m->catalog[i]:NULL;}
bool eg_addons_enabled(const eg_addons_t *m,uint8_t id)
{return find(m,id) && !(m->prefs->disabled_addons&(UINT32_C(1)<<id));}
bool eg_addons_tool_enabled(const eg_addons_t *m,uint16_t id)
{
    if(!m || !m->initialized || !m->tools->initialized)return false;
    for(size_t i=0;i<m->count;i++)if(member(&m->catalog[i],id))return eg_addons_enabled(m,m->catalog[i].id);
    return true;
}
esp_err_t eg_addons_set_enabled(eg_addons_t *m,uint8_t id,bool enabled)
{
    if(!m || !m->initialized || !m->tools->initialized || !m->tools->binding ||
       m->tools->busy || m->tools->closing ||
       (m->tools->binding->events && m->tools->binding->events->dispatching))
        return ESP_ERR_INVALID_STATE;
    const eg_addon_descriptor_t *d=find(m,id);
    if(!d)return ESP_ERR_NOT_FOUND;
    if(eg_addons_enabled(m,id)==enabled)return ESP_OK;
    if(!enabled)for(unsigned i=0;i<2;i++){
        eg_tool_status_t s;
        if(eg_tools_status(m->tools,i!=0,&s) && member(d,s.id) &&
           (s.state==EG_TOOL_STARTING || s.state==EG_TOOL_RUNNING ||
            s.state==EG_TOOL_STOPPING || s.state==EG_TOOL_CLEANUP_FAILED))return ESP_ERR_INVALID_STATE;
    }
    uint32_t bit=UINT32_C(1)<<id;
    if(enabled)m->prefs->disabled_addons&=~bit;
    else m->prefs->disabled_addons|=bit;
    return ESP_OK;
}
