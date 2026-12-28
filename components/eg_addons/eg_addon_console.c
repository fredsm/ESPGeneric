#include "eg_addon_console.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
static const char *spaces(const char *p){while(*p==' ')++p;return p;}
static bool verb(const char **line,const char *word)
{
    const char *p=spaces(*line);size_t n=strlen(word);
    if(strncmp(p,word,n) || (p[n] && p[n]!=' '))return false;
    *line=spaces(p+n);return true;
}
static bool number(const char **line,unsigned max,unsigned *out)
{
    const char *p=spaces(*line);unsigned n=0;
    if(*p<'0' || *p>'9')return false;
    do{
        unsigned digit=(unsigned)(*p++-'0');
        if(digit>max || n>(max-digit)/10u)return false;
        n=n*10u+digit;
    }while(*p>='0' && *p<='9');
    if(*p && *p!=' ')return false;
    *line=spaces(p);*out=n;return true;
}
bool eg_addon_console_line(const char *line,eg_addons_t *m,eg_tool_prefs_state_t *saved,const eg_config_state_t *core)
{
    if(!line)return false;
    bool addons=verb(&line,"addons"),addon=!addons && verb(&line,"addon"),prefs=!addons && !addon && verb(&line,"prefs");
    if(!addons && !addon && !prefs)return false;
    if(!m || !m->initialized || !m->tools->initialized || !saved || !core){puts("Add-ons unavailable");goto done;}
    if(addons && !*line){
        for(size_t i=0;i<eg_addons_count(m);i++){
            const eg_addon_descriptor_t *d=eg_addons_at(m,i);
            printf("%u %s enabled=%u tools=%u\n",(unsigned)d->id,d->name,
                (unsigned)eg_addons_enabled(m,d->id),(unsigned)d->count);
        }
    }else if(addon){
        bool enable=verb(&line,"enable");
        if(!enable && !verb(&line,"disable"))goto invalid;
        unsigned id;
        if(!number(&line,EG_ADDON_LIMIT-1,&id) || *line)goto invalid;
        printf("addon error=%" PRId32 " (RAM only; prefs save to persist)\n",
            (int32_t)eg_addons_set_enabled(m,(uint8_t)id,enable));
    }else if(prefs && verb(&line,"show")){
        if(*line)goto invalid;
        printf("prefs status=%u disabled=0x%08" PRIx32 " grid=%u/%u saved=0x%08" PRIx32 " grid=%u/%u\n",
            (unsigned)saved->status,m->prefs->disabled_addons,(unsigned)m->prefs->columns,(unsigned)m->prefs->rows,
            saved->value.disabled_addons,(unsigned)saved->value.columns,(unsigned)saved->value.rows);
    }else if(prefs && verb(&line,"grid")){
        unsigned c,r;
        if(!number(&line,6,&c) || !number(&line,6,&r) || *line || ((!c)!=(!r)))goto invalid;
        m->prefs->columns=(uint8_t)c;m->prefs->rows=(uint8_t)r;
        puts("Grid staged for next UI boot; prefs save to persist");
    }else if(prefs && verb(&line,"save")){
        if(*line)goto invalid;
        printf("prefs save=%u\n",(unsigned)eg_tool_prefs_save(saved,core,*m->prefs));
    }else goto invalid;
    goto done;
invalid:
    puts("Invalid add-on/preferences command; type help");
done:
    fputs("> ",stdout);fflush(stdout);return true;
}
