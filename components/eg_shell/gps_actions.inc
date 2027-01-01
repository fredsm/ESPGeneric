#include "gps_files.inc"
static void gps_back(eg_shell_t *s)
{
    eg_managers_t *m=MAN(s);
    if(m->confirm){m->confirm=0;changed(s);return;}
    if(m->view==GPS_HOME)back(s);
    else inspect_open(s,m->view==GPS_PLAY?GPS_TRACK:m->view==GPS_SKY?GPS_DETAILS:GPS_HOME);
}
static void gps_stop_log(eg_shell_t *s)
{
    eg_gps_t *g=&eg_gps;
    if(track_sync(IX(s),false))g->message="Save failed - RAM";
    else g->message="Track saved";
    eg_gps_request(GPS_LOG,false,s->now);g->paused=false;
}
static void gps_action(eg_shell_t *s,unsigned a,bool confirmed)
{
    eg_managers_t *m=MAN(s);eg_gps_t *g=&eg_gps;eg_inspector_t *x=IX(s);
    unsigned v=m->view;
    gps_place_t *place=&g->places[g->index];
    gps_point_t *point=v==GPS_CAR?&g->car:v==GPS_HISTORY?&g->last:&place->point;
    if(!confirmed && (a==GP_CLEAR || a==GP_NEW || a==GP_EXPORT ||
        (a==GP_SAVE && eg_gps_point_valid(point)) || (a==GP_TOGGLE && (g->clients&GPS_LOG)))){
        m->confirm=a;changed(s);return;
    }
    g->message=NULL;
    if(a>=GP_DETAILS && a<=GP_SKY){
        if(a==GP_PLAY)g->cursor=0;
        inspect_open(s,GPS_HOME+a-GP_TOGGLE);return;
    }
    esp_err_t e=ESP_OK;
    switch(a){
    case GP_TOGGLE:
        if(g->clients){
            if(g->clients&GPS_LOG)gps_stop_log(s);
            eg_gps_off();
        }else e=eg_gps_request(GPS_MANUAL,true,s->now);
        break;
    case GP_MODE:
        if(g->clients)g->message="Stop GPS first";
        else if(g->fetch)g->mode=(g->mode+1)%3;
        break;
    case GP_SCENE:if(g->scene)g->scene(g->scenario+1);break;
    case GP_DISK:if(!(g->clients&GPS_LOG))g->volume^=1;break;
    case GP_NEXT:g->index=(g->index+1)%GPS_PLACES;break;
    case GP_SAVE:
        if(!eg_gps_qualified()){g->message="Fresh fix required";break;}
        *point=eg_gps_point();
        if(v==GPS_POINTS && !place->name[0])snprintf(place->name,sizeof(place->name),"Point %u",g->index+1);
        e=gps_save();if(!e)g->message=g->store?"Saved":"Saved in session";
        break;
    case GP_NAME:{
        eg_keyboard_layout_request_t layout={.viewport={.width=s->w,.height=s->h},.font_width=6,.font_height=8,
            .input_methods=EG_KEYBOARD_TOUCH};
        eg_keyboard_request_t req={.workspace=g->work,.destination=g->name,
            .workspace_capacity=sizeof(g->work),.destination_capacity=sizeof(g->name),.maximum=15};
        e=eg_keyboard_render_open(s->keys,s->modal,s->keyboard,s->router,&req,&layout);
        if(!e)g->naming=true;
        break;}
    case GP_CLEAR:
        *point=(gps_point_t){0};
        if(v==GPS_POINTS)place->name[0]=0;
        if(v==GPS_HISTORY)g->history=false;
        eg_gps_request(GPS_FIND|GPS_NAV,false,s->now);g->following=false;e=gps_save();break;
    case GP_RETAIN:g->history=!g->history;if(!g->history)g->last=(gps_point_t){0};e=gps_save();break;
    case GP_FIND:{
        unsigned lease=v==GPS_MAP_VIEW?GPS_MAP:v==GPS_CAR?GPS_FIND:GPS_NAV;
        e=eg_gps_request(lease,!(g->clients&lease),s->now);
        g->following=!!(g->clients&(GPS_FIND|GPS_NAV));break;}
    case GP_INTERVAL:g->interval=g->interval==1?5:g->interval==5?15:g->interval==15?30:1;break;
    case GP_START:
        if(g->count || (g->clients&GPS_LOG))break;
        if(g->low){g->message="Low memory";break;}
        e=eg_gps_request(GPS_LOG,true,s->now);
        if(!e){
            e=track_sync(x,true);
            if(e){eg_gps_request(GPS_LOG,false,s->now);g->message="Check track.egt";}
            else{g->due=0;g->stationary=0;g->paused=false;g->split=true;g->dirty=false;}
        }
        break;
    case GP_PAUSE:g->paused=!g->paused;g->split=true;g->stationary=0;break;
    case GP_STOP:gps_stop_log(s);break;
    case GP_RECOVER:e=track_recover(x);if(!e)g->message="Recovered prefix";break;
    case GP_IMPORT:e=track_import(x);if(!e)g->message="GPX imported";break;
    case GP_GUIDE:
        g->playing=false;
        e=eg_gps_request(GPS_NAV,!(g->clients&GPS_NAV),s->now);
        break;
    case GP_NEW:g->cursor=g->count=0;g->dirty=false;g->playing=false;g->message="File retained";break;
    case GP_EXPORT:e=track_export(x);if(!e)g->message="GPX saved";break;
    case GP_REWIND:g->cursor=0;break;
    case GP_STEP:if(g->cursor+1<g->count)g->cursor++;break;
    case GP_BACK:if(g->cursor)g->cursor--;break;
    case GP_RUN:
        eg_gps_request(GPS_NAV,false,s->now);
        g->playing=!g->playing;g->playback_at=s->now;break;
    case GP_FASTER:g->speed=(g->speed+1)%4;break;
    case GP_CANVAS:case GP_CANVAS+20:s->page=1;break;
    case GP_ZOOM:g->zoom=g->zoom==19?13:g->zoom+1;s->page=0;break;
    case GP_EAST:case GP_WEST:case GP_NORTH:case GP_SOUTH:
        if(a==GP_EAST && g->pan_x<4096)g->pan_x+=32;
        if(a==GP_WEST && g->pan_x>-4096)g->pan_x-=32;
        if(a==GP_NORTH && g->pan_y>-4096)g->pan_y-=32;
        if(a==GP_SOUTH && g->pan_y<4096)g->pan_y+=32;
        s->page=0;break;
    case GP_CENTER:g->pan_x=g->pan_y=0;s->page=0;break;
    case GP_LOAD:e=map_load(x);if(!e){inspect_open(s,GPS_MAP_VIEW);return;}break;
    case GP_UNLOAD:g->pack_count=0;break;
    default:return;
    }
    if(e && !g->message)g->message=e==ESP_ERR_NOT_SUPPORTED?"Unsupported":"Operation failed";
    if(s->route==SH_MANAGE)m->message=g->message;
    s->services->value[SH_GPS]=g->power?!!g->clients:-1;
    changed(s);
}
static void gps_tick(eg_shell_t *s)
{
    eg_gps_t *g=&eg_gps;eg_managers_t *m=MAN(s);
    unsigned v=s->route==SH_MANAGE?m->view:0;
    if(g->naming && !s->router->modal){
        g->naming=false;s->dirty=ALL_CELLS;
        if(s->modal->result==EG_KEYBOARD_MODAL_CONFIRMED){
            memcpy(g->places[g->index].name,g->name,sizeof(g->name));
            if(gps_save())m->message="Save failed";
        }
        changed(s);
    }
    if(!eg_managers_allowed(m,EG_REF_GPS)){
        if(g->clients&GPS_LOG)gps_stop_log(s);
        eg_gps_off();
        if(v>=GPS_HOME)eg_shell_home(s);
    }
    unsigned keep=v==GPS_CAR?GPS_FIND:(v==GPS_POINTS || v==GPS_PLAY)?GPS_NAV:v==GPS_MAP_VIEW?GPS_MAP:0;
    if(s->sleeping){
        g->suspended|=keep&g->clients;
        keep=0;
    }else if(g->suspended){
        if(g->suspended&keep){
            if(!eg_gps_request(keep,true,s->now))g->following=keep!=GPS_MAP;
        }
        g->suspended=0;
    }
    unsigned drop=(g->clients&(GPS_MAP|GPS_NAV|GPS_FIND))&~keep;
    if(drop){eg_gps_request(drop,false,s->now);g->following=false;}
    g->low=s->services->pressure;
    eg_gps_poll(s->now);
    if((g->clients&GPS_LOG) && g->dirty && !g->paused && !IX(s)->stage){
        if(track_sync(IX(s),false)){g->paused=true;g->message="Storage interrupted";}
    }
    if(g->history && g->fresh && g->store && s->now>=g->checkpoint){
        g->checkpoint=s->now+300000000;gps_save();
    }
    if(v!=GPS_PLAY)g->playing=false;
    uint64_t delay=g->playing && g->cursor+1<g->count?
        eg_gps_elapsed(&g->track[g->cursor],&g->track[g->cursor+1]):0;
    if(g->playing && s->now-g->playback_at>=(delay>>g->speed)){
        if(g->cursor+1<g->count)g->cursor++;else g->playing=false;
        g->playback_at=s->now;eg_shell_refresh(s);
    }
    if(g->power)s->services->value[SH_GPS]=!!g->clients;
    if(v>=GPS_HOME && !s->sleeping && !s->router->modal && s->now>=g->refresh){
        g->refresh=s->now+(g->low?2000000:500000);
        m->message=g->message;eg_shell_refresh(s);
    }
}
