/* Callisto 38e51cb: recent_tools_usage.h, edge_gesture.h and shortcut view
 * behavior adapted to the ESPGeneric owner loop. See simulator/CALLISTO-LICENSE.txt. */
#include "eg_shell.h"
#include "eg_reference_tools.h"
#include "eg_render_limits.h"
#include "keyboard_reference.h"
#include <stdio.h>
#include <string.h>

#define BIT(i) (UINT64_C(1)<<(i))
#define ALL_CELLS ((1u<<SH_MAX_CELLS)-1u)
static const char *const controls[]={"Light","Wi-Fi","Bluetooth","GPS","SD card","Volume",
    "Rotation","Timeout","Panel","NFC","LoRa","Saving"};
static const char *const titles[]={"Home","Favorites","System","Tools","Recent","Quick controls","Tool","Options"};

uint32_t eg_shell_color(unsigned style,bool foreground)
{
    static const uint32_t palette[][2]={
        {0x09131f,0xe8f2ff},{0x172c41,0xf4f9ff},{0x55e2bf,0x071e23},
        {0x24467a,0xe0efff},{0x142032,0xa5bacf},{0x672e40,0xffdedf},
        {0x09131f,0x68ecd1},{0x09131f,0x93b6de}
    };
    return palette[style][foreground];
}
static eg_ui_t *ui(eg_shell_t *s){return s->router->ui;}
static eg_tools_t *tools(eg_shell_t *s){return ui(s)->tools;}
static const eg_tool_descriptor_t *item(eg_shell_t *s,unsigned i){return eg_tools_at(tools(s),i);}
static unsigned current(eg_shell_t *s)
{
    for(unsigned i=0;i<eg_tools_count(tools(s));i++)if(item(s,i)->id==ui(s)->current)return i;
    return EG_TOOL_LIMIT;
}
static bool ready(eg_shell_t *s,unsigned i)
{
    return item(s,i) && eg_tools_availability(tools(s),item(s,i)->id)==EG_TOOL_READY;
}
/* Pick the latest entries, then the most frequently used remaining ones.
 * Preserve stable catalog IDs for lookup. Never retain results or previews. */
static unsigned recent(eg_shell_t *s,uint8_t *out)
{
    unsigned cap=s->services->history_limit;
    if(cap>6)cap=6;
    uint64_t seen=s->services->private_tools;
    unsigned count=0;
    for(unsigned section=0;section<2;section++){
        for(unsigned n=0;n<cap;n++){
            unsigned best=EG_TOOL_LIMIT;
            for(unsigned i=0;i<eg_tools_count(tools(s));i++){
                if(!s->hits[i] || (seen&BIT(i)) || !ready(s,i))continue;
                if(best==EG_TOOL_LIMIT || (!section && s->used[i]>s->used[best]) ||
                   (section && (s->hits[i]>s->hits[best] ||
                    (s->hits[i]==s->hits[best] && s->used[i]>s->used[best]))))best=i;
            }
            if(best==EG_TOOL_LIMIT)break;
            seen|=BIT(best);
            out[count++]=best;
        }
    }
    return count;
}
static void cell(eg_shell_t *s,int x,int y,int w,int h,unsigned action,unsigned style,const char *label)
{
    if(s->count>=SH_MAX_CELLS || w<1 || h<1)return;
    eg_shell_cell_t *c=&s->cells[s->count];
    eg_shell_cell_t old=*c;
    *c=(eg_shell_cell_t){.box={x,y,w,h},.action=action,.style=style};
    unsigned n=strlen(label),limit=w/6;
    if(limit>=sizeof(c->text))limit=sizeof(c->text)-1;
    if(n>limit)n=limit;
    memcpy(c->text,label,n);
    if(n && label[n])c->text[n-1]='.';
    c->scale=style==SH_CLOCK?4:(s->w>=360 && s->h>=360?3:2);
    while(c->scale>1 && (6*n*c->scale+4u>(unsigned)w || 8*c->scale+4>h))--c->scale;
    if(memcmp(&old.box,&c->box,sizeof(c->box)))s->dirty=ALL_CELLS;
    else if(memcmp(&old,c,sizeof(old)))s->dirty|=1u<<s->count;
    s->count++;
}
static bool running(eg_shell_t *s,unsigned i)
{
    eg_tool_status_t t;
    for(int bg=0;bg<2;bg++)
        if(eg_tools_status(tools(s),bg,&t) && t.id==item(s,i)->id && t.state==EG_TOOL_RUNNING)return true;
    return false;
}
#ifdef EG_MANAGERS
#ifdef EG_INSPECTOR
#include "file_jobs.inc"
#ifdef EG_GPS
#include "eg_gps.h"
#ifdef EG_GEO
#include "geo_state.inc"
#endif
static const char *fix_label(void);
#endif
#endif
#define MAN(s) ((s)->services->manager)
#ifdef EG_LOCK
#include "private_state.inc"
#endif
static void manager_draw(eg_shell_t *);
static void manager_apply(eg_shell_t *);
static void manager_action(eg_shell_t *,unsigned);
static void manager_leave(eg_shell_t *,bool);
static bool hidden(eg_shell_t *s,unsigned i)
{
    mg_entry_t *e=eg_manager_entry(&MAN(s)->live.layout,item(s,i)->id,false);
    return e && (e->flags&MG_HIDE);
}
#endif
static void collection(eg_shell_t *s,int y,int height,int gap)
{
    uint8_t order[EG_TOOL_LIMIT];
    unsigned n=0;
    bool quick=s->route==SH_QUICK;
    if(quick){
        for(unsigned j=0;j<SH_CONTROLS;j++){
            unsigned i=j;
#ifdef EG_MANAGERS
            i=MAN(s)->live.layout.controls[j];
#endif
            if(s->services->value[i]>=0)order[n++]=i;
        }
        order[n++]=SH_CONTROLS;
        order[n++]=SH_CONTROLS+1;
#ifdef EG_LOCK
        order[n++]=SH_CONTROLS+2;
#endif
    }else if(s->route==SH_RECENT)n=recent(s,order);
    else{
#ifdef EG_MANAGERS
        const mg_layout_t *layout=&MAN(s)->live.layout;
        for(unsigned j=0;j<=MG_ENTRIES;j++)
            for(unsigned i=0;i<eg_tools_count(tools(s));i++){
                if(hidden(s,i) || (s->route!=SH_TOOLS && !(s->pins&BIT(i))))continue;
                if(j<MG_ENTRIES?layout->order[j].id==item(s,i)->id:
                   !memchr(order,i,n))order[n++]=i;
            }
#else
        for(unsigned i=0;i<eg_tools_count(tools(s));i++)
            if(s->route==SH_TOOLS || (s->pins&BIT(i)))order[n++]=i;
#endif
    }
    unsigned cols=(!s->list||quick)&&s->w>=228?(s->w>=620?3:2):1;
    unsigned rows=height<80?2:height<180?3:4;
#ifdef EG_MANAGERS
    if(!quick && !s->list){
        mg_layout_t *l=&MAN(s)->live.layout;
        if(l->cols && cols>l->cols)cols=l->cols;
        if(l->rows && rows>l->rows)rows=l->rows;
        if(MAN(s)->live.keys.large)cols=1;
    }
#endif
    unsigned cap=cols*rows;
    s->pages=n?(n+cap-1)/cap:1;
    if(s->page>=s->pages)s->page=0;
    if(!n)cell(s,gap,y,s->w-2*gap,height,0,SH_DIM,s->route==SH_FAVORITES?"Hold a tool to pin":"No recent tools");
    for(unsigned j=0;j<cap && s->page*cap+j<n;j++){
        unsigned i=order[s->page*cap+j];
        int w=(s->w-gap)/cols,h=height/rows;
        int x=gap+(int)(j%cols)*w,top=y+(int)(j/cols)*h;
        char label[48];
        unsigned action,style;
        if(quick){
            if(i>=SH_CONTROLS){
                action=i==SH_CONTROLS?SH_LOCK:SH_SLEEP;
                style=SH_BLUE;
                snprintf(label,sizeof(label),"%s",i==SH_CONTROLS?"Touch lock":"Screen off");
#ifdef EG_LOCK
                if(i==SH_CONTROLS+2){action=DEVICE_GATE;strcpy(label,"Lock device");}
#endif
            }else{
                int v=s->services->value[i];
                bool pending=s->services->pending&BIT(i);
                action=!pending&&(s->services->writable&BIT(i))?SH_CONTROL+i:0;
                style=!action?SH_DIM:v?SH_TEAL:SH_CARD;
#ifdef EG_STUDIO_SHELL
                if(i==SH_PANEL && s->services->panel_prompt)snprintf(label,sizeof(label),"%s",s->services->panel_prompt);
                else
#endif
                if(pending)snprintf(label,sizeof(label),"%s ...",controls[i]);
                else if(i==SH_LIGHT||i==SH_VOLUME||i==SH_TIMEOUT)
                    snprintf(label,sizeof(label),"%s %d%s",controls[i],v,i==SH_TIMEOUT?"s":"%");
                #ifdef EG_GPS
                else if(i==SH_GPS)snprintf(label,sizeof(label),"GPS %s %u",fix_label(),(unsigned)__builtin_popcount(eg_gps.clients));
#endif
                else snprintf(label,sizeof(label),"%s %s",controls[i],v?"ON":"OFF");
            }
        }else{
            const eg_tool_descriptor_t *d=item(s,i);
            action=SH_TOOL+i;
            bool pin=s->pins&BIT(i);
            style=!ready(s,i)?SH_DIM:pin?SH_BLUE:SH_CARD;
            const char *prefix=running(s,i)?"> ":pin?"* ":"";
            if(s->route==SH_RECENT && j+s->page*cap>=s->services->history_limit)prefix="FREQ ";
            snprintf(label,sizeof(label),"%s%s",prefix,d->name);
        }
        cell(s,x,top,w-gap,h-gap,action,style,label);
    }
}
static void detail(eg_shell_t *s,int y,int h,int g)
{
    unsigned i=current(s);
    if(i>=EG_TOOL_LIMIT)return;
    const eg_tool_descriptor_t *d=item(s,i);
    int w=s->w-2*g,third=h/3;
    cell(s,g,y,w,third,0,SH_BASE,d->name);
    if(s->route==SH_OPTIONS){
        cell(s,g,y+third,w,third-g,SH_PIN,SH_BLUE,(s->pins&BIT(i))?"Unpin":"Pin favorite");
        cell(s,g,y+2*third,w,third-g,SH_OPEN,SH_TEAL,"Open");
        return;
    }
    eg_tool_status_t t;
    bool active=eg_ui_current_run(ui(s),&t) && t.state==EG_TOOL_RUNNING;
    bool can=ready(s,i) && d->ops;
    bool wait=d->id==EG_REF_WAIT;
    char value[32];
    const char *state=can?(d->category==EG_TOOL_SYSTEM?"System":"Utilities"):"Unavailable";
    if(t.state==EG_TOOL_COMPLETED){
        snprintf(value,sizeof(value),"%lu %s",(unsigned long)t.result.value,
                 d->id==EG_REF_UPTIME?"sec":d->id==EG_REF_FREE_HEAP?"bytes":"");
        state=wait?"Complete":value;
    }else if(active)state="Running";
    else if(t.state==EG_TOOL_CANCELLED)state="Cancelled";
    else if(t.state==EG_TOOL_FAILED || t.state==EG_TOOL_CLEANUP_FAILED)state="Failed";
    if(can && d->ops->argument_types[0] && !wait){state="Args required";can=false;}
    cell(s,g,y+third,w,third,0,SH_CAPTION,state);
    cell(s,g,y+2*third,w,third-g,active||can?SH_RUN:0,active?SH_DANGER:can?SH_TEAL:SH_DIM,
         active?"Cancel":!can?"Unavailable":wait?"Input":"Run");
}
static void compose(eg_shell_t *s)
{
    int w=s->w,h=s->h,g=h<100?1:w<300?5:9;
    int bar=h<100?12:h/9>62?62:h/9;
    int body=h-2*bar-g;
    s->count=0;s->painting=0;s->x=s->y=0;s->pages=1;
    cell(s,0,0,w,h,0,SH_BASE,"");
    if(s->sleeping)return;
#ifdef EG_LOCK
    if(eg_lock.locked){
        char clock[24];snprintf(clock,sizeof clock,"%02u %02u",s->services->minutes/60,s->services->minutes%60);
        cell(s,g,g,w-2*g,h/2-g,0,SH_CLOCK,clock);
        const char *prompt=priv.waiting?"Checking...":eg_lock.book[0].broken?"Recovery required":
            eg_lock.book[0].retry>s->now?"Wait and retry":MAN(s)->message?"Retry PIN":"Enter PIN";
        cell(s,g,h/2,w-2*g,h/2-g,DEVICE_GATE,SH_TEAL,prompt);return;
    }
#ifdef EG_WALLET
    if(private_view(s) && priv.screen==PRIV_SCAN){
        cell(s,0,0,w,h,CLOSE_CODE,SH_BASE,"");return;
    }
#endif
#endif
    if(s->locked){
        cell(s,g,h/3,w-2*g,h/3,SH_LOCK,SH_BLUE,"Hold to unlock");
        return;
    }
    char info[36];
    unsigned route=s->route;
#ifdef EG_MANAGERS
    if(route==SH_MANAGE){manager_draw(s);return;}
#endif
    const char *heading=titles[route];
#ifdef EG_STUDIO_SHELL
    if(s->services->value[SH_PANEL]>0 && s->services->panel_prompt)heading=s->services->panel_prompt;
    else
#endif
    if(s->failed)heading="Action failed";
    else if(s->services->pressure)heading="Low memory";
    else if(route==SH_HOME && s->services->battery>=0){
        snprintf(info,sizeof(info),"ESP  /  %s%d%%",s->services->charging?"+":"",s->services->battery);
        heading=info;
    }
#ifdef EG_MANAGERS
    if(route==SH_TOOLS || route==SH_QUICK){
        cell(s,g,g,w/2-g,bar-g,SH_TOP,SH_CAPTION,
#ifdef EG_STUDIO_SHELL
            s->services->panel_prompt && s->services->value[SH_PANEL]>0?"Panel stop":
#endif
            route==SH_TOOLS?"Tools":"Controls");
        cell(s,w/2+g,g,w/2-2*g,bar-g,route==SH_TOOLS?15:16,SH_BLUE,route==SH_TOOLS?"Manage":"Settings");
    }else
#endif
    cell(s,g,g,w-2*g,bar-g,route==SH_HOME?SH_CONTROLS_OPEN:SH_TOP,SH_CAPTION,heading);
    if(route==SH_HOME || route==SH_STATUS){
        unsigned min=s->services->wall_clock?s->services->minutes:(unsigned)(s->now/60000000u);
        if(route==SH_HOME)snprintf(info,sizeof(info),"%02u:%02u",min/60%24,min%60);
        else snprintf(info,sizeof(info),"%u tools",(unsigned)eg_tools_count(tools(s)));
        cell(s,g,bar,w-2*g,body/2,0,SH_CLOCK,info);
        cell(s,g,bar+body/2,w-2*g,body/4,0,SH_CAPTION,route==SH_STATUS?
            (s->services->pressure?"Memory pressure":"Device status"):s->services->wall_clock?"Local time":"Uptime");
#ifdef EG_INSPECTOR
        if(s->services->inspector->stage)
            cell(s,g,bar+body*3/4,w-2*g,body/4-g,17,SH_TEAL,"File transfer");
        else
#endif
        cell(s,g,bar+body*3/4,w-2*g,body/4-g,SH_CONTROLS_OPEN,SH_CARD,"Quick controls");
    }else if(route==SH_DETAIL || route==SH_OPTIONS)detail(s,bar+g,body,g);
    else collection(s,bar+g,body,g);
    int half=(w-g)/2;
    if(route==SH_HOME){
        cell(s,g,h-bar,half-g,bar-g,SH_HISTORY,SH_BLUE,"Recent");
        cell(s,g+half,h-bar,half-g,bar-g,SH_DRAWER,SH_TEAL,"Tools");
    }else{
        cell(s,g,h-bar,half-g,bar-g,SH_BACK,SH_CARD,"< Back");
        unsigned a=route==SH_TOOLS?SH_LAYOUT:route==SH_RECENT?SH_CLEAR:SH_TOP;
        const char *label=a==SH_LAYOUT?(s->list?"Grid":"List"):a==SH_CLEAR?"Clear":"Home";
        if(s->pages>1){
            snprintf(info,sizeof(info),"%u/%u >",s->page+1,s->pages);
            cell(s,g+half,h-bar,half/2-g,bar-g,SH_NEXT,SH_BLUE,info);
            half+=half/2;
        }
        cell(s,g+half,h-bar,w-half-2*g,bar-g,a,SH_TEAL,label);
    }
}

void eg_shell_refresh(eg_shell_t *s)
{
    unsigned old=s->count;
    compose(s);
    if(old!=s->count || s->editing)s->dirty=ALL_CELLS;
}
static void changed(eg_shell_t *s)
{
    s->contact=0;
    s->click_due=0;
    s->key=0;
    s->failed=false;
    s->router->stale=s->router->input->count;
    eg_shell_refresh(s);
}
void eg_shell_home(eg_shell_t *s)
{
#ifdef EG_LOCK
    if(eg_lock.locked)return;
    if(private_view(s))private_reset(s,false);
#endif
    if(s->router->modal || s->locked || s->sleeping)return;
#ifdef EG_MANAGERS
    if(s->route==SH_MANAGE && MAN(s)->editing){manager_leave(s,true);return;}
#endif
    eg_ui_home(ui(s));
    s->route=SH_HOME;s->depth=s->page=0;
    changed(s);
}
static void push(eg_shell_t *s,unsigned route)
{
    if(s->route==route)return;
    if(s->depth==5){
        memmove(s->stack,s->stack+1,4*sizeof(*s->stack));
        s->depth--;
    }
    s->stack[s->depth++]=(eg_shell_route_t){s->route,s->page};
    s->route=route;s->page=0;
    changed(s);
}
static void back(eg_shell_t *s)
{
    if(!s->depth){eg_shell_home(s);return;}
    if(s->route==SH_DETAIL || s->route==SH_OPTIONS)eg_ui_back(ui(s));
    eg_shell_route_t r=s->stack[--s->depth];
    s->route=r.route;s->page=r.page;
    changed(s);
}
static void record(eg_shell_t *s,unsigned i)
{
    if(s->services->private_tools&BIT(i))return;
    if(s->hits[i]!=UINT16_MAX)s->hits[i]++;
    s->used[i]=++s->sequence;
}
static esp_err_t validate(void *ctx,const char *text,uint16_t n)
{
    (void)ctx;
    return eg_reference_wait_value(text,n)?ESP_OK:ESP_ERR_INVALID_ARG;
}
static esp_err_t launch(eg_shell_t *s,uint32_t ms)
{
    eg_tool_argument_t arg={.type=EG_TOOL_VALUE_U32,.value.number=ms};
    uint32_t token=0;
    esp_err_t e=eg_ui_launch(ui(s),ms?&arg:NULL,ms?1:0,s->now,&token);
    if(token)s->owned=token;
    return e;
}
static esp_err_t run(eg_shell_t *s)
{
    eg_tool_status_t t;
    if(eg_ui_current_run(ui(s),&t) && t.state==EG_TOOL_RUNNING)
        return s->owned==t.token?eg_tools_cancel_run(tools(s),s->owned):ESP_ERR_INVALID_STATE;
    if(ui(s)->current!=EG_REF_WAIT)return launch(s,0);
    eg_keyboard_layout_request_t view={.viewport={.width=s->w,.height=s->h},
        .font_width=6,.font_height=8,.input_methods=EG_KEYBOARD_TOUCH};
    eg_keyboard_request_t request={.workspace=s->work,.destination=s->value,
        .workspace_capacity=sizeof(s->work),.destination_capacity=sizeof(s->value),
        .maximum=5,.validate=validate,.initial_mode=EG_KEYBOARD_MODE_DIGITS_ONLY};
    esp_err_t e=eg_keyboard_render_open(s->keys,s->modal,s->keyboard,s->router,&request,&view);
    s->editing=!e;
    return e;
}
#ifdef EG_LOCK
void eg_shell_secure_stop(eg_shell_t *s){
    private_reset(s,true);private_owner=NULL;
}
#endif
void eg_shell_display(eg_shell_t *s,bool awake)
{
#ifdef EG_LOCK
    if(!awake){
        if(s->router->modal)eg_keyboard_modal_close(s->modal);
        if(eg_lock.book[0].configured || eg_lock.book[0].broken)private_gate(s);
        else if(private_view(s))eg_shell_home(s);
        eg_lock_all();
    }
#endif
    if(s->router->modal)return;
#ifdef EG_MANAGERS
    s->last_input=s->now;
#endif
    s->sleeping=!awake;
    changed(s);
}
#ifdef EG_MANAGERS
#include "manager_views.inc"
#endif
static void act(eg_shell_t *s,unsigned a,bool hold)
{
    esp_err_t e=ESP_OK;
    s->failed=false;
#ifdef EG_LOCK
    if(priv.waiting){
        if(a==SH_BACK || a==SH_TOP || a==DEVICE_GATE){
            private_reset(s,true);
            if(!eg_lock.locked)eg_shell_home(s);
            changed(s);
        }
        return;
    }
    if(eg_lock.locked){
        if(a==DEVICE_GATE && !hold && !eg_lock.book[0].broken && s->now>=eg_lock.book[0].retry)
            private_input(s,UNLOCK_DEVICE);
        return;
    }
    if(a==DEVICE_GATE){private_gate(s);return;}
    if(a==SECURITY){private_open(s,PRIV_PREFS);return;}
#endif
    if(s->locked){
        if(a==SH_LOCK && hold){s->locked=false;changed(s);}
        return;
    }
#ifdef EG_STUDIO_SHELL
    if(s->services->panel_prompt && a==SH_TOP && (s->route==SH_QUICK || s->route==SH_TOOLS) && s->services->value[SH_PANEL]>0){
        s->services->change(s->services->context,SH_CONTROLS);
        changed(s);return;
    }
#endif
    if(hold && a<SH_TOOL)return;
#ifdef EG_MANAGERS
#ifdef EG_INSPECTOR
#ifdef EG_GPS
    if(a==SH_CONTROL+SH_GPS){
        if(inspect_allowed(s,EG_REF_GPS)){
            if(eg_gps.clients&GPS_LOG)inspect_launch(s,EG_REF_GPS);
            else gps_action(s,GP_TOGGLE,true);
        }
        return;
    }
#endif
    if(a==17){inspect_launch(s,EG_REF_FILES);return;}
#endif
    if(s->route==SH_MANAGE || a==15 || a==16){
        if(!hold && a)manager_action(s,a);
        return;
    }
#endif
    if(a>=SH_TOOL){
        unsigned i=a-SH_TOOL;
        if(!item(s,i))return;
#ifdef EG_INSPECTOR
        if(!hold && inspect_launch(s,item(s,i)->id))return;
#endif
        if(ui(s)->current==item(s,i)->id){
            while(s->depth && s->route!=SH_DETAIL && s->route!=SH_OPTIONS)back(s);
            return;
        }
        if(!eg_ui_open(ui(s),item(s,i)->id)){
            if(!hold)record(s,i);
            push(s,hold?SH_OPTIONS:SH_DETAIL);
        }
        return;
    }
    if(a>=SH_CONTROL){
        unsigned i=a-SH_CONTROL;
        if(i>=SH_CONTROLS || !(s->services->writable&BIT(i)) ||
           (s->services->pending&BIT(i)) || !s->services->change)return;
        e=s->services->change(s->services->context,i);
    }else switch(a){
        case SH_TOP:eg_shell_home(s);return;
        case SH_BACK:back(s);return;
        case SH_DRAWER:push(s,SH_TOOLS);return;
        case SH_CONTROLS_OPEN:push(s,SH_QUICK);return;
        case SH_HISTORY:push(s,SH_RECENT);return;
        case SH_NEXT:s->page=(s->page+1)%s->pages;break;
        case SH_PREV:if(s->page)s->page--;break;
        case SH_LOCK:s->locked=true;break;
        case SH_SLEEP:eg_shell_display(s,false);return;
        case SH_CLEAR:memset(s->hits,0,sizeof(s->hits));memset(s->used,0,sizeof(s->used));s->sequence=0;break;
        case SH_LAYOUT:s->list=!s->list;s->page=0;
#ifdef EG_MANAGERS
            MAN(s)->live.layout.list=s->list;
            MAN(s)->revision++;
#endif
            break;
        case SH_RUN:e=run(s);break;
        case SH_OPEN:
#ifdef EG_INSPECTOR
            if(ui(s)->current==EG_REF_DIAGNOSTICS
#ifdef EG_LOCK
               || ui(s)->current==EG_REF_VAULT || ui(s)->current==EG_REF_WALLET
#endif
                || ui(s)->current==EG_REF_FILES
#ifdef EG_GPS
               || ui(s)->current==EG_REF_GPS
#endif
            ){
                uint16_t id=ui(s)->current;
                back(s);inspect_launch(s,id);return;
            }
#endif
            s->route=SH_DETAIL;record(s,current(s));break;
        case SH_PIN:
#ifdef EG_MANAGERS
        {
            mg_entry_t *entry=eg_manager_entry(&MAN(s)->live.layout,ui(s)->current,true);
            if(!entry){s->failed=true;eg_shell_refresh(s);return;}
            entry->flags^=MG_PIN;
            MAN(s)->revision++;
        }
#endif
        s->pins^=BIT(current(s));back(s);return;
        default:return;
    }
    changed(s);
    if(e){s->failed=true;eg_shell_refresh(s);}
}
void eg_shell_update(eg_shell_t *s,uint64_t now)
{
    uint64_t previous=s->now;
    s->now=now;
#ifdef EG_MANAGERS
    eg_managers_t *m=MAN(s);
    m->pressure=s->services->pressure;
#ifdef EG_LOCK
    private_tick(s);
#endif
#ifdef EG_INSPECTOR
    inspect_poll(s);
#ifdef EG_GPS
    gps_tick(s);
#endif
    if(s->naming && IX(s)->editor && !s->router->modal){
        s->naming=false;s->dirty=ALL_CELLS;inspect_name(s);
    }
#endif
    if(s->naming && !s->router->modal){
        s->naming=false;
        if(s->modal->result==EG_KEYBOARD_MODAL_CONFIRMED)
            memcpy(m->draft.profiles.slot[m->slot].name,s->name,sizeof(s->name));
        s->dirty=ALL_CELLS;eg_shell_refresh(s);
    }
    if(s->revision!=m->revision){manager_apply(s);eg_shell_refresh(s);}
#endif
    if(s->editing && !s->router->modal){
        s->editing=false;s->dirty=ALL_CELLS;
        if(s->modal->result==EG_KEYBOARD_MODAL_CONFIRMED){
            uint32_t ms=eg_reference_wait_value(s->value,strlen(s->value));
            s->failed=!ms || ui(s)->current!=EG_REF_WAIT || launch(s,ms);
        }
        memset(s->value,0,sizeof(s->value));
        eg_shell_refresh(s);
    }
#ifdef EG_MANAGERS
    int timeout=s->services->value[SH_TIMEOUT];
    if(!s->last_input || s->router->modal || s->sleeping || s->contact || s->key)
        s->last_input=now;
    if(timeout>0 && now>s->last_input && now-s->last_input>=(uint64_t)timeout*1000000u &&
       !s->router->modal && !s->sleeping){
        eg_shell_display(s,false);return;
    }
#endif
    if(s->router->modal || s->sleeping || s->locked)return;
#ifdef EG_LOCK
    if(eg_lock.locked)return;
#endif
    if(s->click_due && now>=s->click_due){
        s->click_due=0;
#ifdef EG_MANAGERS
        if(s->route==SH_MANAGE)return;
        if(m->live.keys.short_action==1){push(s,SH_TOOLS);return;}
        if(m->live.keys.short_action==2){manager_action(s,16);return;}
#endif
        push(s,SH_RECENT);
    }
    if(s->route==SH_FAVORITES || s->route==SH_STATUS){
        bool found=false;
        for(unsigned i=0;i<s->services->screen_count && i<3;i++)
            if(s->services->screens[i]==s->route)found=true;
        if(!found)eg_shell_home(s);
    }
    if(s->route==SH_DETAIL){
        eg_tool_status_t t;
        eg_ui_current_run(ui(s),&t);
        if(t.state!=s->run_state){s->run_state=t.state;eg_shell_refresh(s);}
    }
    if(s->route==SH_HOME && previous/60000000!=now/60000000)eg_shell_refresh(s);
}
void eg_shell_init(eg_shell_t *s,eg_ui_input_t *router,eg_keyboard_t *keyboard,
                   eg_keyboard_modal_t *modal,eg_keyboard_render_t *keys,eg_shell_services_t *services)
{
    *s=(eg_shell_t){.router=router,.keyboard=keyboard,.modal=modal,.keys=keys,.services=services,
        .w=router->ui->display->provider->info.width,.h=router->ui->display->provider->info.height};
#ifdef EG_INSPECTOR
    eg_inspector_t *x=IX(s);
#if defined(EG_LOCK) && defined(ESP_PLATFORM)
    eg_memory_info_t pools={0};eg_memory_snapshot(&pools);
    size_t free_bytes=pools.psram.free>pools.internal.free?pools.psram.free:pools.internal.free;
    eg_lock_init(eg_native_private,free_bytes);
#endif
#ifdef EG_LOCK
    private_owner=x;
    if(eg_lock.io && eg_lock.io!=private_backend){private_store=eg_lock.io;eg_lock.io=private_backend;}
#endif
    x->watch.service=x->fs;
    for(unsigned i=0;i<x->fs->count;i++)x->watch.generation[i]=1;
    eg_storage_watch=&x->watch;
#endif
    router->shell=true;router->context=s;router->view=eg_shell_event;
    eg_shell_home(s);
#ifdef EG_MANAGERS
#ifdef EG_GPS
    gps_restore();
#ifdef EG_GEO
    geo.owner=x;eg_gps.shutdown=gps_shutdown;
    eg_gps.release_map=geo_deactivate;
#endif
#endif
    manager_apply(s);
    s->route=MAN(s)->live.layout.start;
    eg_shell_refresh(s);
#endif
}
static unsigned hit(eg_shell_t *s,unsigned x,unsigned y)
{
    for(unsigned i=1;i<s->count;i++){
        eg_display_region_t b=s->cells[i].box;
        if(x>=b.x && x-b.x<b.width && y>=b.y && y-b.y<b.height)return s->cells[i].action;
    }
    return 0;
}
static void horizontal(eg_shell_t *s,int step)
{
    eg_shell_services_t *cfg=s->services;
    int n=cfg->screen_count;
    if(n<1 || n>3)return;
    int i=0;
    while(i<n && cfg->screens[i]!=s->route)i++;
    unsigned next=cfg->screens[(i+n+step)%n];
    s->route=next<=SH_STATUS?next:SH_HOME;
    s->page=0;changed(s);
}
esp_err_t eg_shell_event(void *context,uint16_t tool,const eg_input_event_t *e)
{
    (void)tool;
    eg_shell_t *s=context;
    if(s->router->modal)return ESP_OK;
#ifdef EG_STUDIO_SHELL
    if(s->services->takeover)s->services->takeover();
#endif
#ifdef EG_MANAGERS
    s->last_input=s->now;
#endif
    if(e->source!=EG_INPUT_TOUCH){
        if(!s->services->button || e->value!=s->services->button)return ESP_OK;
        if(e->kind==EG_INPUT_PRESS){
            if(s->sleeping)eg_shell_display(s,true);
            else if(!s->locked)s->key=1;
        }else if(s->key && e->kind==EG_INPUT_LONG_PRESS)eg_shell_home(s);
        else if(s->key && e->kind==EG_INPUT_RELEASE){
            s->key=0;
            if(s->click_due && s->now<s->click_due)eg_shell_display(s,false);
            else s->click_due=s->now+1000u*s->services->double_ms;
        }
        return ESP_OK;
    }
    if(e->kind==EG_INPUT_TOUCH_DOWN){
        if(s->sleeping){eg_shell_display(s,true);return ESP_OK;}
        s->origin=hit(s,e->x,e->y);
        s->start_x=e->x;s->start_y=e->y;s->contact=1;
        return ESP_OK;
    }
    if(e->kind==EG_INPUT_TOUCH_CANCEL){s->contact=0;return ESP_OK;}
    if(e->kind==EG_INPUT_TOUCH_MOVE)return ESP_OK;
    if(e->kind==EG_INPUT_TOUCH_UP){s->contact=s->contact==1?2:0;return ESP_OK;}
    if(s->contact!=2)return ESP_OK;
    s->contact=0;
    if(e->kind==EG_INPUT_TAP || e->kind==EG_INPUT_TOUCH_HOLD){
        if(s->origin==hit(s,e->x,e->y))act(s,s->origin,e->kind==EG_INPUT_TOUCH_HOLD);
        return ESP_OK;
    }
#ifdef EG_LOCK
    if(eg_lock.locked)return ESP_OK;
#endif
    if(s->locked)return ESP_OK;
    bool root=s->route<=SH_STATUS;
    bool up=e->kind==EG_INPUT_SWIPE_UP,down=e->kind==EG_INPUT_SWIPE_DOWN;
    bool right=e->kind==EG_INPUT_SWIPE_RIGHT,left=e->kind==EG_INPUT_SWIPE_LEFT;
#ifdef EG_MANAGERS
    if(s->route==SH_MANAGE){
        if(right && s->start_x<s->w/10)manager_leave(s,false);
        else if(left || up)manager_action(s,SH_NEXT);
        else if(right || down)manager_action(s,SH_PREV);
        return ESP_OK;
    }
    if(root && MAN(s)->live.layout.swap){bool t=up;up=down;down=t;}
    if(root && MAN(s)->live.layout.reverse){bool t=left;left=right;right=t;}
#endif
    if(root){
        if(left||right)horizontal(s,left?1:-1);
        else if(up||down)push(s,up?SH_TOOLS:SH_QUICK);
    }else if(right && s->start_x<s->w/10)back(s);
    else if(s->route==SH_QUICK && up)back(s);
    else if(s->route==SH_TOOLS || s->route==SH_RECENT){
        if(down && !s->page)back(s);
        else if(down || right)act(s,SH_PREV,false);
        else if(left || (up && s->page+1<s->pages))act(s,SH_NEXT,false);
    }else if(s->route==SH_QUICK){
        if(left||right)act(s,left?SH_NEXT:SH_PREV,false);
    }else if(down && s->start_y<s->h/10 && s->start_x>=s->w/4 && s->start_x<3*s->w/4)push(s,SH_QUICK);
    else if(up && s->start_y>=s->h-s->h/10 && s->start_x>=s->w/8 && s->start_x<7*s->w/8)push(s,SH_TOOLS);
    return ESP_OK;
}
static uint32_t color(unsigned style,bool ink,unsigned format)
{
    uint32_t rgb=eg_shell_color(style,ink);
    if(format==EG_DISPLAY_MONO1)return ink!=(style==SH_TEAL);
    if(format==EG_DISPLAY_RGB565)return ((rgb>>8)&0xf800)|((rgb>>5)&0x7e0)|((rgb>>3)&31);
    return rgb;
}
#ifdef EG_GPS
#include <stdlib.h>
#include "gps_canvas.inc"
#endif
esp_err_t eg_shell_packet(eg_shell_t *s,eg_display_t *display,void *scratch,size_t capacity,bool *pending)
{
    uint8_t budget=EG_UI_RENDER_PACKET_LIMIT;
    size_t bytes=eg_render_limits(&budget);
    if(bytes>capacity)bytes=capacity;
    unsigned f=display->provider->info.format;
    while(budget-- && s->painting<s->count){
        if(!(s->dirty&(1u<<s->painting))){s->painting++;continue;}
        eg_shell_cell_t *c=&s->cells[s->painting];
        esp_err_t e;
#ifdef EG_WALLET
        if(private_view(s) && priv.screen==PRIV_SCAN && c->action==CLOSE_CODE)
            e=private_packet(s,display,scratch,bytes);
        else
#endif
#ifdef EG_GPS
        if(s->route==SH_MANAGE && MAN(s)->view>=GPS_HOME && c->action==GP_CANVAS)
            e=gps_packet(s,display,c->box,scratch,bytes);
        else
#endif
        e=eg_render_keyboard_packet(display,&c->box,c->text,strlen(c->text),c->scale,
            color(c->style,true,f),color(c->style,false,f),0,0,scratch,bytes,&s->x,&s->y);
        if(e)return e;
        if(s->y==c->box.height){s->painting++;s->x=s->y=0;}
    }
    *pending=s->painting<s->count;
    if(!*pending)s->dirty=0;
    return ESP_OK;
}
