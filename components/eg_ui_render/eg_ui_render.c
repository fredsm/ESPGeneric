#include "eg_ui_render.h"
#include "eg_render_limits.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ui_render_t)<=64,"UI render context budget");
#endif
#define BIT(n) (UINT64_C(1)<<(n))
#define FULL UINT8_MAX

esp_err_t eg_ui_render_init(eg_ui_render_t *r,eg_ui_t *u,eg_display_t *d)
{
    if(!r || !u || !d || u->display!=d)return ESP_ERR_INVALID_ARG;
    if(!u->initialized || !d->initialized)return ESP_ERR_INVALID_STATE;
    *r=(eg_ui_render_t){.ui=u,.display=d,.region=FULL,.focus=EG_UI_RENDER_NO_FOCUS};
    return ESP_OK;
}
void eg_ui_render_invalidate(eg_ui_render_t *r)
{
    if(r){r->valid=false;r->dirty=0;r->region=FULL;r->x=r->y=0;}
}
void eg_ui_render_actions(eg_ui_render_t *r,bool enabled)
{
    if(r && r->actions!=enabled){r->actions=enabled;eg_ui_render_invalidate(r);}
}
#ifdef EG_RENDER_KEYBOARD
void eg_ui_render_argument_action(eg_ui_render_t *r,uint16_t tool)
{
    if(r && r->argument_tool!=tool){r->argument_tool=tool;eg_ui_render_invalidate(r);}
}
#endif
static bool action_layout(const eg_ui_render_t *r,const eg_ui_status_t *s)
{return r->actions && s->current && s->grid.width>=18 && s->grid.height>=24;}
static bool eligible(const eg_ui_render_t *r,const eg_ui_status_t *s)
{
    if(!action_layout(r,s) || !s->display_active)return false;
    const eg_tool_descriptor_t *d=eg_tools_find(r->ui->tools,s->current);
    if(!d || !d->ops ||
#ifdef EG_RENDER_KEYBOARD
        (d->ops->argument_types[0] && s->current!=r->argument_tool) ||
#else
        d->ops->argument_types[0] ||
#endif
        eg_tools_availability(r->ui->tools,s->current)!=EG_TOOL_READY)return false;
    for(unsigned i=0;i<2;i++){
        eg_tool_status_t status;
        if(eg_tools_status(r->ui->tools,i!=0,&status) && (!i || status.id==s->current) &&
            (status.state==EG_TOOL_STARTING || status.state==EG_TOOL_RUNNING ||
             status.state==EG_TOOL_STOPPING || status.state==EG_TOOL_CLEANUP_FAILED))return false;
    }
    return true;
}
bool eg_ui_render_run_control(const eg_ui_render_t *r,eg_display_region_t *out)
{
    eg_ui_status_t s;
    if(!out || !r || !r->valid || r->dirty || !r->action_ready ||
       eg_ui_status(r->ui,&s) || r->revision!=s.revision || !eligible(r,&s))return false;
    uint16_t y=(uint16_t)((uint32_t)s.grid.height*2u/3u);
    *out=(eg_display_region_t){0,y,s.grid.width,(uint16_t)(s.grid.height-y)};
    return true;
}
static void mark(eg_ui_render_t *r,uint8_t region)
{
    r->dirty|=BIT(region);
    if(r->region==region)r->x=r->y=0;
}
static uint8_t font_scale(const eg_display_region_t *p)
{
    unsigned small=p->width<p->height?p->width:p->height;
    return small>=200?4:small>=100?3:small>=48?2:1;
}
static const char *run_label(const eg_tool_descriptor_t *d,eg_tool_availability_t a,
                             const eg_tool_status_t *run)
{
    if(run->token)switch(run->state){
        case EG_TOOL_STARTING:case EG_TOOL_RUNNING:case EG_TOOL_STOPPING:return "RUNNING";
        case EG_TOOL_COMPLETED:return "COMPLETE";
        case EG_TOOL_CANCELLED:return "CANCELLED";
        case EG_TOOL_FAILED:return "FAILED";
        case EG_TOOL_CLEANUP_FAILED:return "CLEANUP FAILED";
        default:break;
    }
    if(a==EG_TOOL_DISABLED)return "DISABLED";
    if(!d || !d->ops)return "INFORMATION";
    return a==EG_TOOL_READY?"READY":"UNAVAILABLE";
}
/* A bounded decimal result without stdio or a formatting allocation. */
static void result_label(char out[32],const eg_tool_result_t *result)
{
    const char *prefix="COMPLETE: ";
    size_t n=strlen(prefix);memcpy(out,prefix,n);
    uint32_t value=result->value;
    if(result->type==EG_TOOL_VALUE_BOOL){
        const char *word=value?"YES":"NO";strcpy(out+n,word);return;
    }
    if(result->type==EG_TOOL_VALUE_I32 && (value&UINT32_C(0x80000000))){
        out[n++]='-';value=0u-value;
    }
    char digits[10];unsigned count=0;
    do{digits[count++]=(char)('0'+value%10u);value/=10u;}while(value);
    while(count)out[n++]=digits[--count];
    out[n]=0;
}
static esp_err_t packet(eg_ui_render_t *r,const eg_ui_status_t *s,
    const eg_tool_status_t *run,void *scratch,size_t capacity)
{
    eg_display_region_t box={0,0,s->grid.width,s->grid.height};
    const char *label="";char result[32];
    bool selected=false,muted=false,tile=false;
    if(s->current){
        const eg_tool_descriptor_t *d=eg_tools_find(r->ui->tools,s->current);
        bool actions=action_layout(r,s);
        uint16_t cut=box.height/(actions?3u:2u);
        uint16_t end=actions?(uint16_t)((uint32_t)box.height*2u/3u):box.height;
        if(r->region==1 && cut){box.height=cut;label=d?d->name:"";}
        else if(r->region==2){
            box.y=cut;box.height=(uint16_t)(end-cut);
            label=run_label(d,eg_tools_availability(r->ui->tools,s->current),run);
            if(run->state==EG_TOOL_COMPLETED && run->result.type>=EG_TOOL_VALUE_BOOL &&
               run->result.type<=EG_TOOL_VALUE_U32){result_label(result,&run->result);label=strlen(result)>box.width/6u?result+10:result;}
        }else if(r->region==3 && actions){
            box.y=end;box.height-=end;tile=true;selected=r->action_ready;
            label=selected?
#ifdef EG_RENDER_KEYBOARD
                (s->current==r->argument_tool?"INPUT":"RUN"):
#else
                "RUN":
#endif
                eg_tools_availability(r->ui->tools,s->current)==EG_TOOL_DISABLED?"DISABLED":
                d && d->ops && d->ops->argument_types[0]?"ARGS REQUIRED":"UNAVAILABLE";
        }
    } else if(r->region){
        const eg_tool_descriptor_t *d=eg_ui_item(r->ui,r->region-1u);
        if(!d || !eg_ui_grid_cell(&s->grid,r->region-1u,&box))return ESP_ERR_INVALID_STATE;
        label=d->name;tile=true;selected=r->focus==r->region-1u;
        muted=eg_tools_availability(r->ui->tools,d->id)!=EG_TOOL_READY;
    } else if(!eg_tools_count(r->ui->tools))label="NO TOOLS";
    uint8_t format=r->display->provider->info.format;
    uint32_t fg,bg;
    if(format==EG_DISPLAY_MONO1){fg=selected?0:1;bg=selected?1:0;}
    else if(format==EG_DISPLAY_RGB565){
        fg=selected?0:muted?0x9cf3:0xffff;bg=selected?0x7e9f:tile?0x2104:0x0841;
    }else{
        fg=selected?0:muted?0x9ca0a0:0xffffff;bg=selected?0x78d0ff:tile?0x202028:0x080810;
    }
    uint8_t scale=font_scale(&box);
    size_t count=strlen(label);
    while(scale>1 && (count>box.width/(6u*scale) || box.height<8u*scale))--scale;
    esp_err_t e=eg_render_label_packet(r->display,&box,label,count,scale,fg,bg,
        scratch,capacity,&r->x,&r->y);
    if(!e && r->y==box.height){
        r->dirty&=~BIT(r->region);r->region=FULL;r->x=r->y=0;
    }
    return e;
}
esp_err_t eg_ui_render_step(eg_ui_render_t *r,uint8_t focus,uint8_t budget,
    void *scratch,size_t capacity,bool *pending)
{
    if(!pending)return ESP_ERR_INVALID_ARG;
    *pending=false;
    if(!r || !r->ui || !r->display || !scratch || capacity<EG_RENDER_MIN_BYTES || !budget)
        return ESP_ERR_INVALID_ARG;
    eg_ui_status_t s;esp_err_t e=eg_ui_status(r->ui,&s);
    if(e || !s.display_active){eg_ui_render_invalidate(r);return e;}
    eg_tool_status_t run={0};
    (void)eg_ui_current_run(r->ui,&run);
    uint32_t ready=r->ui->tools->capabilities->ready;
    const uint32_t *policy_revision=r->ui->tools->binding->policy_revision;
    uint32_t policy=policy_revision?*policy_revision:0;
    bool action=eligible(r,&s);
    unsigned cells=(unsigned)s.grid.columns*s.grid.rows;
    if(s.current || focus>=cells || !eg_ui_item(r->ui,focus))focus=EG_UI_RENDER_NO_FOCUS;
    if(!r->valid || r->revision!=s.revision){
        eg_ui_render_invalidate(r);
        if(s.current)r->dirty=BIT(2)|(s.grid.height>=2?BIT(1):0)|(action_layout(r,&s)?BIT(3):0);
        else{
            r->dirty=BIT(0);
            for(unsigned i=0;i<cells;i++)if(eg_ui_item(r->ui,(uint8_t)i))r->dirty|=BIT(i+1);
        }
    }else if(s.current){
        if(r->ready!=ready || r->policy!=policy || r->token!=run.token || r->state!=run.state ||
           r->result!=run.result.value || r->result_type!=run.result.type ||
           r->error!=run.error || r->cleanup!=run.cleanup_error)mark(r,2);
        if(action_layout(r,&s) && (r->action_ready!=action || r->policy!=policy))mark(r,3);
    }else{
        if(r->ready!=ready || r->policy!=policy)for(unsigned i=0;i<cells;i++){
            const eg_tool_descriptor_t *d=eg_ui_item(r->ui,(uint8_t)i);
            if(d && (r->policy!=policy || (d->required&(r->ready^ready))))mark(r,(uint8_t)(i+1));
        }
        if(r->focus!=focus){
            if(r->focus<cells)mark(r,r->focus+1u);
            if(focus<cells)mark(r,focus+1u);
        }
    }
    r->revision=s.revision;r->ready=ready;r->focus=focus;r->valid=true;r->policy=policy;r->action_ready=action;
    r->token=run.token;r->state=run.state;r->result=run.result.value;
    r->result_type=run.result.type;r->error=run.error;r->cleanup=run.cleanup_error;
    size_t bytes=eg_render_limits(&budget);
    if(bytes>capacity)bytes=capacity;
    while(budget-- && r->dirty){
        if(r->region==FULL){
            r->region=0;
            while(!(r->dirty&BIT(r->region)))++r->region;
        }
        e=packet(r,&s,&run,scratch,bytes);
        if(e){eg_ui_render_invalidate(r);return e;}
    }
    *pending=r->dirty!=0;
    return ESP_OK;
}
