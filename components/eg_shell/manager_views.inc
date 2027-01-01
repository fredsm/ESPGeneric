/* Included by eg_shell.c only in ui-managers compositions. Shared packet and
 * LVGL cell model, with the same event dispatcher for touch and replay. */
#include <stdarg.h>
#include "eg_memory.h"
enum { HUB,LAYOUT,SETTINGS,CATALOG,BUNDLES,PROFILES,DISPLAY,KEYS,POWER,CARDS,INFO };
enum { OPEN_LAYOUT=128,OPEN_SETTINGS,OPEN_TOOLS,OPEN_ADDONS,OPEN_PROFILES,OPEN_DISPLAY,
       OPEN_KEYS,OPEN_POWER,OPEN_CARDS,OPEN_INFO, SAVE=140,APPLY,RESET,DISCARD,GO_HOME,
       SCREENS=150,START,SWAP,REVERSE,GRID,LIST,CONTROL,SELECT,PIN,HIDE,FIRST,EXPORT,IMPORT,
       SLOT=165,COPY,LOAD,RENAME,DELETE_SLOT,BRIGHT=170,TIMEOUT,DOUBLE,SHORT,LARGE,SAVING,
       FILTER=180,TOGGLE,OPEN_RUN,GROUP,BUNDLE,INSPECT=190,INSTALL,ROLLBACK,REMOVE };
static const char *const views[]={"Manage","Layout Manager","Settings","Tools Manager","Add-on Manager",
    "Profiles","Display","Input","Power","Packages","Device"
#ifdef EG_INSPECTOR
    ,"Diagnostics","Memory Details","Tasks & Resources","Events","Crash History","Report","File Manager","Browse","Details","Preview","Transfer"
#ifdef EG_GPS
    ,"GPS","Satellites","Maps","Map Packages","Waypoints","Track Logger","Car Finder","History","Assistance","Receiver","Playback","Satellite sky"
#endif
#endif
};
static const char *const availability[]={"Unavailable","Not compiled","Unsupported","Not configured",
    "No provider","Inactive","Ready","Disabled"};
static void manager_apply(eg_shell_t *s)
{
    eg_managers_t *m=MAN(s);
    mg_layout_t *l=&m->live.layout;
    memcpy(s->services->screens,l->screens,3);
    s->services->screen_count=l->count;
    s->services->double_ms=m->live.keys.double_ms;
    s->list=l->list;s->pins=0;
    for(unsigned i=0;i<eg_tools_count(tools(s));i++){
        mg_entry_t *e=eg_manager_entry(l,item(s,i)->id,false);
        if(e && (e->flags&MG_PIN))s->pins|=BIT(i);
        if(hidden(s,i) || !ready(s,i))s->hits[i]=s->used[i]=0;
    }
    s->revision=m->revision;
}
typedef struct { eg_shell_t *s; int g,bar,h; unsigned count,rows; } menu_t;
static void row(menu_t *p,unsigned a,unsigned style,const char *fmt,...)
{
    unsigned i=p->count++;
    eg_shell_t *s=p->s;
    if(i/p->rows!=s->page)return;
    char text[52];
    va_list args;va_start(args,fmt);vsnprintf(text,sizeof(text),fmt,args);va_end(args);
    cell(s,p->g,p->bar+(i%p->rows)*p->h,s->w-2*p->g,p->h-p->g,a,style,text);
}
static const eg_addon_descriptor_t *parent_of(eg_managers_t *m,uint16_t id)
{
    for(size_t i=0;i<eg_addons_count(m->addons);i++){
        const eg_addon_descriptor_t *a=eg_addons_at(m->addons,i);
        for(unsigned j=0;j<a->count;j++)if(a->tools[j]==id)return a;
    }
    return NULL;
}
static bool match(eg_shell_t *s,unsigned i)
{
    const eg_tool_descriptor_t *d=item(s,i);
    switch(MAN(s)->filter){
    case 1:return d->category==EG_TOOL_SYSTEM;
    case 2:return d->category==EG_TOOL_UTILITIES;
    case 3:return ready(s,i);
    case 4:return running(s,i);
    case 5:return parent_of(MAN(s),d->id)!=NULL;
    default:return true;
    }
}
static void choose_tool(eg_shell_t *s,bool next)
{
    eg_managers_t *m=MAN(s);
    unsigned n=eg_tools_count(tools(s)),start=0;
    for(unsigned i=0;i<n;i++)if(item(s,i)->id==m->selected)start=i+next;
    m->selected=0;
    for(unsigned i=0;i<n;i++){
        unsigned j=(start+i)%n;
        if(match(s,j)){m->selected=item(s,j)->id;break;}
    }
}
#ifdef EG_INSPECTOR
#include <limits.h>
#include "inspector_views.inc"
#include "inspector_actions.inc"
#ifdef EG_GPS
#include "gps_views.inc"
#include "gps_actions.inc"
#endif
#endif
#ifdef EG_LOCK
#include "private_views.inc"
#include "private_actions.inc"
#endif
static void manager_draw(eg_shell_t *s)
{
    eg_managers_t *m=MAN(s);
    int w=s->w,h=s->h,g=h<100?1:w<300?5:9,bar=h<100?12:h/8>64?64:h/8;
    unsigned rows=h<100?2:h<400?4:6;
    if(m->live.keys.large && rows>2)rows--;
    menu_t menu={s,g,bar+g,(h-2*bar-g)/(int)rows,0,rows};
    const char *title=m->message?m->message:
#ifdef EG_LOCK
        m->view==PRIVATE_VIEW?private_title():
#endif
        views[m->view];
    if(m->pressure && !m->message)title="Low memory";
    if(m->confirm)title="Tap again to confirm";
    cell(s,g,g,w-2*g,bar-g,SH_TOP,m->confirm?SH_DANGER:SH_CAPTION,title);
    mg_layout_t *l=&m->draft.layout;
    const eg_tool_descriptor_t *d=eg_tools_find(tools(s),m->selected);
    const eg_addon_descriptor_t *a;
    const mg_profile_t *profile=m->draft.profiles.slot+m->slot;
    static const char *const filters[]={"All","System","Utilities","Ready","Running","In bundle"};
    static const char *const short_names[]={"Recent","Tools","Settings"};
#define R(...) row(&menu,__VA_ARGS__)
#ifdef EG_LOCK
    if(m->view==PRIVATE_VIEW)private_rows(&menu);
    else
#endif
#ifdef EG_INSPECTOR
#ifdef EG_GPS
    if(m->view>=GPS_HOME)gps_rows(&menu);
    else
#endif
    if(m->view>=HEALTH)inspect_draw(&menu);
    else
#endif
    switch(m->view){
    case HUB:
        for(int i=1;i<=4;i++)R(OPEN_LAYOUT+i-1,i==1?SH_TEAL:SH_CARD,"%s",views[i]);
        R(OPEN_PROFILES,SH_BLUE,"Saved layouts");
        R(OPEN_INFO,SH_BLUE,"Device details");
        break;
    case LAYOUT:{
        mg_entry_t *e=eg_manager_entry(l,m->selected,false);
        R(SCREENS,SH_CARD,"%s",l->count==1?"Home":l->count==2?"Home / Favorites":
          l->screens[1]==1?"Home / Favs / System":"Home / System / Favs");
        R(START,SH_CARD,"Start   %s",titles[l->start]);
        R(GRID,SH_CARD,l->cols?"Grid   %u x %u":"Grid   Adaptive",l->cols,l->rows);
        R(LIST,SH_CARD,"Tools   %s",l->list?"List":"Grid");
        R(SWAP,SH_CARD,"Up   %s",l->swap?"Quick controls":"Tools");
        R(REVERSE,SH_CARD,"Direction   %s",l->reverse?"Reverse":"Normal");
        R(CONTROL,SH_CARD,"Top   %s",controls[l->controls[0]]);
        if(d){
            R(SELECT,SH_BLUE,"%s >",d->name);
            R(PIN,SH_CARD,"%s",e && (e->flags&MG_PIN)?"Unpin favorite":"Pin favorite");
            R(HIDE,SH_CARD,"%s",e && (e->flags&MG_HIDE)?"Show shortcut":"Hide shortcut");
            R(FIRST,SH_CARD,"Move to front");
        }
#ifdef EG_INSPECTOR
        R(LAYOUT_DISK,SH_CARD,"Media %s",IX(s)->exchange?"SD":"Internal");
        R(LAYOUT_SLOT,SH_CARD,"File layout%u.eg",IX(s)->slot+1);
#endif
        R(EXPORT,SH_BLUE,"Export layout");R(IMPORT,SH_BLUE,"Import to draft");
        break;}
    case SETTINGS:
#ifdef EG_LOCK
        R(SECURITY,SH_TEAL,"Security");
#endif
        if(s->services->writable&((1u<<SH_LIGHT)|(1u<<SH_TIMEOUT)))R(OPEN_DISPLAY,SH_TEAL,"Display");
        R(OPEN_KEYS,SH_CARD,"Input and access");
        if(s->services->writable&(1u<<SH_POWER))R(OPEN_POWER,SH_CARD,"Power");
        R(OPEN_INFO,SH_CARD,"Device details");
        R(OPEN_LAYOUT,SH_BLUE,"Layout Manager");
        R(OPEN_PROFILES,SH_BLUE,"Saved layouts");
        break;
    case CATALOG:
        R(FILTER,SH_BLUE,"Filter   %s",filters[m->filter]);
        if(!d){R(0,SH_DIM,"No matching tools");break;}
        a=parent_of(m,d->id);
        R(SELECT,SH_CARD,"%u   %s >",d->id,d->name);
        R(TOGGLE,SH_TEAL,"Choice   %s",eg_managers_disabled(&m->draft.policy,d->id)?"Disabled":"Enabled");
        R(0,SH_DIM,"Live   %s",availability[eg_tools_availability(tools(s),d->id)]);
        R(0,SH_DIM,"Bundle   %s",a?a->name:"None");
        R(OPEN_RUN,SH_BLUE,eg_manager_busy(m,d->id)?"Return to tool":"Open tool");
        R(0,SH_DIM,"Needs 0x%lx  %s",(unsigned long)d->required,d->ops && d->ops->argument_types[0]?"Input":"No args");
        R(0,SH_DIM,"Budget   %s",m->pressure?"Pressure":"Check at launch");
        break;
    case BUNDLES:
        R(OPEN_CARDS,SH_BLUE,"Local packages");
        a=eg_addons_at(m->addons,m->selected);
        if(a){
            R(GROUP,SH_CARD,"Built in   %s >",a->name);
            R(BUNDLE,SH_TEAL,"Choice   %s",m->draft.bundles&BIT(a->id)?"Disabled":"Enabled");
            for(unsigned i=0;i<a->count;i++)R(0,SH_DIM,"%s",eg_tools_find(tools(s),a->tools[i])->name);
        }
        break;
    case PROFILES:
        R(SLOT,SH_BLUE,"%u   %s >",m->slot+1,profile->name[0]?profile->name:"Empty");
        R(COPY,SH_CARD,"Copy current here");
        if(profile->name[0]){
            R(LOAD,SH_CARD,"Load in editor");R(RENAME,SH_CARD,"Rename");
            R(DELETE_SLOT,SH_DANGER,"Delete profile");
        }
        break;
    case DISPLAY:
        if(s->services->writable&BIT(SH_LIGHT))R(BRIGHT,SH_CARD,"Brightness   %u%%",m->draft.display.brightness);
        if(s->services->writable&BIT(SH_TIMEOUT))R(TIMEOUT,SH_CARD,m->draft.display.timeout?
            "Standby   %u sec":"Standby   Off",m->draft.display.timeout);
        break;
    case KEYS:
        if(s->services->button){
            R(DOUBLE,SH_CARD,"Double press   %u ms",m->draft.keys.double_ms);
            R(SHORT,SH_CARD,"Short   %s",short_names[m->draft.keys.short_action]);
        }else R(0,SH_DIM,"No action key");
        R(LARGE,SH_CARD,"Large rows   %s",m->draft.keys.large?"On":"Off");break;
    case POWER:R(SAVING,SH_CARD,"Power saving   %s",m->draft.saving?"On":"Off");break;
    case CARDS:{
        const mg_card_t *c=&m->live.package.active;
        if(!m->io.verify || !m->io.candidate){R(0,SH_DIM,"No trusted source");break;}
        R(INSPECT,SH_BLUE,"Inspect local card");
        if(m->inspected.version){
            R(0,SH_DIM,"v%u   Display only",m->inspected.version);
            R(0,SH_CARD,"%s",m->inspected.text);
            R(INSTALL,SH_TEAL,c->version?"Update":"Install");
        }
        if(c->version){
            R(0,SH_BLUE,"Active v%u",c->version);
            R(0,SH_CARD,"%s",c->text);
            if(m->live.package.previous.version)R(ROLLBACK,SH_CARD,"Roll back");
            R(REMOVE,SH_DANGER,"Remove");
        }
        break;}
    case INFO:{
        eg_memory_info_t memory;
        eg_memory_snapshot(&memory);
        R(0,SH_BLUE,"%s",m->io.board?m->io.board:"Device");
        R(0,SH_CARD,"%u x %u",s->w,s->h);
        R(0,SH_CARD,"%u compiled tools",(unsigned)eg_tools_count(tools(s)));
        R(0,SH_CARD,"%u bundles",(unsigned)eg_addons_count(m->addons));
        R(0,SH_DIM,"Internal free %u KiB",(unsigned)(memory.internal.free/1024));
        R(0,SH_DIM,"PSRAM heap %u MiB",(unsigned)(memory.psram.total/1048576));
        R(0,SH_DIM,"Manager   %u B",(unsigned)sizeof(*m));
        R(0,SH_DIM,m->blocked?"Blocked store 0x%lx":"Preferences OK",(unsigned long)m->blocked);
        break;}
    }
    if(m->editing){
        R(APPLY,SH_BLUE,"Apply for session");
        R(RESET,SH_DANGER,"Restore defaults");
    }
#undef R
    s->pages=menu.count?(menu.count+rows-1)/rows:1;
    if(s->page>=s->pages){s->page=0;compose(s);return;}
    if(!m->editing && s->pages==1){
        int half=(w-g)/2;
        cell(s,g,h-bar,half-g,bar-g,SH_BACK,SH_CARD,"Back");
        cell(s,g+half,h-bar,w-half-2*g,bar-g,SH_TOP,SH_TEAL,"Home");
        return;
    }
    int third=(w-g)/3;
    cell(s,g,h-bar,third-g,bar-g,SH_BACK,SH_CARD,m->editing?"Cancel":"Back");
    char page[16];snprintf(page,sizeof(page),"%u/%u >",s->page+1,s->pages);
    cell(s,g+third,h-bar,third-g,bar-g,s->pages>1?SH_NEXT:SH_TOP,SH_BLUE,s->pages>1?page:"Home");
    cell(s,g+2*third,h-bar,w-2*third-2*g,bar-g,m->editing?SAVE:SH_TOP,SH_TEAL,m->editing?"Save":"Home");
}
static void manager_open(eg_shell_t *s,unsigned v)
{
    eg_managers_t *m=MAN(s);
    static const uint8_t scope[]={MG_COUNT,MG_LAYOUT,MG_COUNT,MG_POLICY,MG_BUNDLES,
        MG_PROFILES,MG_DISPLAY,MG_KEYS,MG_POWER,MG_COUNT,MG_COUNT};
    m->view=v;m->message=NULL;m->confirm=0;m->selected=0;m->filter=0;s->page=0;
    m->expected=m->revision;
    if(v==LAYOUT || v==CATALOG)choose_tool(s,false);
    if(v==DISPLAY){
        if(s->services->value[SH_LIGHT]>=0)m->live.display.brightness=s->services->value[SH_LIGHT];
        if(s->services->value[SH_TIMEOUT]>=0)m->live.display.timeout=s->services->value[SH_TIMEOUT];
    }
    if(v==POWER)m->live.saving=s->services->value[SH_POWER]>0;
    if(scope[v]<MG_COUNT)eg_managers_begin(m,scope[v]);
    changed(s);
}
static bool dirty(eg_managers_t *m)
{
    return m->editing && memcmp(&m->draft,&m->live,sizeof(m->live));
}
static void manager_leave(eg_shell_t *s,bool home)
{
#ifdef EG_LOCK
    if(private_view(s)){
        if(!home && !priv.waiting && priv.screen!=PRIV_LIST){private_list(s);MAN(s)->message=NULL;MAN(s)->confirm=0;changed(s);return;}
        private_reset(s,false);
        if(home)eg_shell_home(s);else back(s);
        return;
    }
#endif
    eg_managers_t *m=MAN(s);
#ifdef EG_INSPECTOR
#ifdef EG_GPS
    if(m->view>=GPS_HOME && !home){gps_back(s);return;}
#endif
    if(m->view>=HEALTH && !home){inspect_back(s);return;}
#endif
    unsigned target=home?GO_HOME:DISCARD;
    if(dirty(m) && m->confirm!=target){m->confirm=target;changed(s);return;}
    eg_managers_cancel(m);
    if(home)eg_shell_home(s);
    else if(m->view==HUB)back(s);
    else manager_open(s,m->view==DISPLAY || m->view==KEYS || m->view==POWER?SETTINGS:HUB);
}
static void manager_action(eg_shell_t *s,unsigned action)
{
    eg_managers_t *m=MAN(s);
    if(action==15 || action==16){push(s,SH_MANAGE);manager_open(s,action==15?HUB:SETTINGS);return;}
    if(action==SH_BACK || action==SH_TOP){manager_leave(s,action==SH_TOP);return;}
    bool confirmed=m->confirm==action;
    m->message=NULL;m->confirm=0;
    if(action==SH_NEXT || action==SH_PREV){
        if(s->pages>1)s->page=(s->page+(action==SH_NEXT?1:s->pages-1))%s->pages;
        changed(s);return;
    }
#ifdef EG_LOCK
    if(private_view(s)){private_action(s,action,confirmed);return;}
#endif
#ifdef EG_INSPECTOR
#ifdef EG_GPS
    if(m->view>=GPS_HOME){gps_action(s,action,confirmed);return;}
#endif
    if(m->view>=HEALTH){inspect_action(s,action,confirmed);return;}
    if(action==LAYOUT_DISK){IX(s)->exchange^=1;changed(s);return;}
    if(action==LAYOUT_SLOT){IX(s)->slot=(IX(s)->slot+1)%3;changed(s);return;}
#endif
    if(!confirmed && (action==RESET || action==DELETE_SLOT || action==INSTALL ||
        action==REMOVE || action==ROLLBACK || (action==COPY && m->draft.profiles.slot[m->slot].name[0]) ||
        (dirty(m) && (action==OPEN_CARDS || action==OPEN_RUN || action==LOAD || action==IMPORT)))){
        m->confirm=action;changed(s);return;
    }
    if(action>=OPEN_LAYOUT && action<=OPEN_INFO){
        eg_managers_cancel(m);manager_open(s,action-OPEN_LAYOUT+1);return;
    }
    mg_layout_t *l=&m->draft.layout;
    mg_profile_t *profile=&m->draft.profiles.slot[m->slot];
    esp_err_t err=ESP_OK;
    switch(action){
    case SAVE:case APPLY:{
        unsigned v=m->view;
        err=eg_managers_commit(m,m->expected,action==SAVE);
        if(!err){
            manager_apply(s);
            manager_open(s,v==DISPLAY||v==KEYS||v==POWER?SETTINGS:HUB);
            m->message=action==SAVE?"Saved":"Applied until restart";
        }
        break;}
    case RESET:eg_managers_reset(m);s->page=0;break;
    case SCREENS:
        if(l->count==3 && l->screens[1]==1){l->screens[1]=2;l->screens[2]=1;}
        else{
            l->count=l->count==3?1:l->count+1;
            l->screens[0]=0;l->screens[1]=1;l->screens[2]=2;
            if(l->start>=l->count)l->start=0;
        }
        break;
    case START:
        for(unsigned i=0;i<l->count;i++)if(l->screens[i]==l->start){
            l->start=l->screens[(i+1)%l->count];break;
        }
        break;
    case SWAP:l->swap^=1;break;
    case REVERSE:l->reverse^=1;break;
    case GRID:{
        static const uint8_t grids[][2]={{0,0},{2,2},{3,2},{3,3},{4,3},{4,4}};
        unsigned i=0;
        while(i<6 && (grids[i][0]!=l->cols || grids[i][1]!=l->rows))i++;
        i=i>=5?0:i+1;
        l->cols=grids[i][0];l->rows=grids[i][1];break;}
    case LIST:l->list^=1;break;
    case CONTROL:
        for(unsigned i=0;i<MG_CONTROLS;i++){
            uint8_t id=l->controls[0];memmove(l->controls,l->controls+1,MG_CONTROLS-1);
            l->controls[MG_CONTROLS-1]=id;
            if(s->services->value[l->controls[0]]>=0)break;
        }
        break;
    case SELECT:choose_tool(s,true);break;
    case PIN:case HIDE:case FIRST:{
        mg_entry_t *e=eg_manager_entry(l,m->selected,true);
        if(!e){err=ESP_ERR_NO_MEM;break;}
        if(action==FIRST){
            mg_entry_t tmp=*e;
            memmove(l->order+1,l->order,(size_t)(e-l->order)*sizeof(*e));l->order[0]=tmp;
        }else e->flags^=action==PIN?MG_PIN:MG_HIDE;
        m->message=action==PIN?(e->flags&MG_PIN?"Pinned":"Unpinned"):
            action==HIDE?(e->flags&MG_HIDE?"Hidden":"Visible"):"Moved to front";
        break;}
    case EXPORT:case IMPORT:
        err=eg_managers_transfer(m,action==EXPORT);
        if(!err)m->message=action==EXPORT?"Exported":"Review imported draft";
        break;
    case SLOT:m->slot=(m->slot+1)%MG_PROFILES_MAX;break;
    case COPY:
        profile->layout=m->live.layout;
        if(!profile->name[0])snprintf(profile->name,sizeof(profile->name),"Layout %u",m->slot+1);
        break;
    case DELETE_SLOT:memset(profile,0,sizeof(*profile));break;
    case RENAME:{
        eg_keyboard_layout_request_t v={.viewport={.width=s->w,.height=s->h},.font_width=6,.font_height=8,
            .input_methods=EG_KEYBOARD_TOUCH};
        eg_keyboard_request_t r={.workspace=s->rename,.destination=s->name,
            .workspace_capacity=sizeof(s->rename),.destination_capacity=sizeof(s->name),.maximum=11};
        err=eg_keyboard_render_open(s->keys,s->modal,s->keyboard,s->router,&r,&v);
        s->naming=!err;break;}
    case LOAD:{
        mg_layout_t tmp=profile->layout;
        eg_managers_cancel(m);manager_open(s,LAYOUT);m->draft.layout=tmp;break;}
    case BRIGHT:
        m->draft.display.brightness=m->draft.display.brightness>=90?20:m->draft.display.brightness+10;
        if(m->io.apply){err=m->io.apply(MG_DISPLAY,&m->draft);if(!err)m->preview=true;}
        break;
    case TIMEOUT:{
        uint16_t t=m->draft.display.timeout;
        m->draft.display.timeout=!t?5:t<30?30:t<60?60:t<300?300:t<3600?3600:0;break;}
    case DOUBLE:m->draft.keys.double_ms=m->draft.keys.double_ms>=600?200:m->draft.keys.double_ms+100;break;
    case SHORT:m->draft.keys.short_action=(m->draft.keys.short_action+1)%3;break;
    case LARGE:m->draft.keys.large^=1;break;
    case SAVING:m->draft.saving^=1;break;
    case FILTER:m->filter=(m->filter+1)%6;choose_tool(s,false);break;
    case TOGGLE:if(!eg_managers_toggle(m,m->selected))err=ESP_ERR_INVALID_ARG;break;
    case GROUP:m->selected=(m->selected+1)%eg_addons_count(m->addons);break;
    case BUNDLE:m->draft.bundles^=BIT(eg_addons_at(m->addons,m->selected)->id);break;
    case OPEN_RUN:{
        uint16_t id=m->selected;
        if(eg_tools_availability(tools(s),id)!=EG_TOOL_READY){err=ESP_ERR_INVALID_STATE;break;}
        eg_managers_cancel(m);eg_shell_home(s);
#ifdef EG_INSPECTOR
        if(inspect_launch(s,id))return;
#endif
        if(!eg_ui_open(ui(s),id)){record(s,current(s));push(s,SH_DETAIL);}
        return;}
    case INSPECT:err=eg_managers_inspect(m);break;
    case INSTALL:case ROLLBACK:case REMOVE:
        err=eg_managers_package(m,action-INSTALL);
        if(!err){
            m->expected=m->revision;m->inspected=(mg_card_t){0};
            m->message=action==REMOVE?"Removed":action==INSTALL?"Installed":"Rolled back";
        }
        break;
    default:return;
    }
    if(err)m->message=err==ESP_ERR_NO_MEM?"Budget refused":err==ESP_ERR_INVALID_STATE?
        "Busy or stale":err==ESP_ERR_INVALID_ARG?"Check values":err==ESP_ERR_NOT_SUPPORTED?
        "Unsupported or invalid":"Storage unavailable";
    changed(s);
}
