#include "gps_files.inc"
#ifdef EG_GEO
#include "geo_ui.inc"
#endif
#ifdef EG_GEO
static esp_err_t gps_shutdown(void)
{
    eg_gps_t *g=&eg_gps;
    geo.aid=0;geo_deactivate();
    if(g->dirty && track_sync(geo.owner,false)){
        g->paused=true;g->message="Save pending";
        return ESP_ERR_INVALID_STATE;
    }
    eg_gps_off();
    if(g->clients)return ESP_ERR_INVALID_STATE;
    g->count=g->saved=g->cursor=0;g->playing=false;
    geo_track_free();
    return ESP_OK;
}
#endif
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
/* Publish a place only when the backing store accepts the whole checkpoint. */
static void gps_commit_place(gps_place_t candidate,unsigned group)
{
    eg_gps_t *g=&eg_gps;
    unsigned slot=g->index;
    gps_place_t old=g->places[slot];
    unsigned previous=g->group[slot];
    if(eg_gps_place_valid(&candidate.point)){
        if(!candidate.name[0])snprintf(candidate.name,sizeof(candidate.name),"Point %u",slot+1);
        for(unsigned i=0;i<GPS_PLACES;i++)if(i!=slot && g->group[i]==group &&
            !strcmp(g->places[i].name,candidate.name)){g->message="Name in use";return;}
    }
    g->places[slot]=candidate;g->group[slot]=group;
    if(gps_save()){
        g->places[slot]=old;g->group[slot]=previous;g->message="Save failed";return;
    }
    g->message=g->store?"Saved":"Saved in session";
}
static void gps_select_place(eg_shell_t *s,unsigned action)
{
    eg_gps_t *g=&eg_gps;
    for(unsigned step=1;step<GPS_PLACES;step++){
        unsigned i=(g->index+step)%GPS_PLACES;
        if(action==GP_SEARCH && !strstr(g->places[i].name,g->name))continue;
        if(action==GP_SAME_GROUP && (g->group[i]!=g->group[g->index] || !g->places[i].name[0]))continue;
        if(g->clients&GPS_NAV)eg_gps_request(GPS_NAV,false,s->now);
        g->following=false;g->index=i;s->page=0;return;
    }
    if(action==GP_SEARCH && strstr(g->places[g->index].name,g->name)){s->page=0;return;}
    g->message="No other match";
}
static void gps_action(eg_shell_t *s,unsigned a,bool confirmed)
{
    eg_managers_t *m=MAN(s);eg_gps_t *g=&eg_gps;eg_inspector_t *x=IX(s);
    unsigned v=m->view;
    gps_place_t *place=&g->places[g->index];
    gps_point_t *point=v==GPS_CAR?&g->car:v==GPS_HISTORY?&g->last:&place->point;
#ifdef EG_GEO
    if(!confirmed && (a==GP_INSTALL_MAP || a==GP_REMOVE_MAP || a==GP_WPT_IN || a==GP_WPT_OUT)){
        geo.install_rev=generation(x,g->volume);geo.install_volume=g->volume;
    }
    if(confirmed && (a==GP_INSTALL_MAP || a==GP_REMOVE_MAP || a==GP_WPT_IN || a==GP_WPT_OUT) &&
       (!geo.install_rev || geo.install_volume!=g->volume || geo.install_rev!=generation(x,g->volume))){
        m->message="Media changed";changed(s);return;
    }
    if(!confirmed && (a==GP_INSTALL_MAP || a==GP_WPT_OUT || a==GP_WPT_IN || a==GP_REMOVE_MAP || a==GP_RESTORE || a==GP_BACKUP)){
        m->confirm=a;changed(s);return;
    }
#endif
    if(!confirmed && (a==GP_CLEAR || a==GP_NEW || a==GP_EXPORT ||
        ((a==GP_SAVE || a==GP_COORD) && eg_gps_place_valid(point)) || (a==GP_TOGGLE && (g->clients&GPS_LOG)))){
        m->confirm=a;changed(s);return;
    }
    g->message=NULL;
#ifdef EG_GEO
    if((geo.no_map && (a==GP_MAP || a==GP_PACKS)) || (geo.no_log && a==GP_TRACK)){
        g->message="Disabled";changed(s);return;
    }
#endif
    if(a>=GP_DETAILS && a<=GP_SKY){
        if(a==GP_PLAY){g->cursor=0;g->route=0;}
        inspect_open(s,GPS_HOME+a-GP_TOGGLE);return;
    }
    esp_err_t e=ESP_OK;
#ifdef EG_GEO
    if(a==GP_RECOVER || a==GP_IMPORT || (a==GP_START && !g->low))geo_track_prepare(x);
#endif
    switch(a){
    case GP_TOGGLE:
        if(g->clients){
            if(g->clients&GPS_LOG)gps_stop_log(s);
            eg_gps_off();
        }else e=eg_gps_request(GPS_MANUAL,true,s->now);
        break;
    case GP_MODE:
        if(g->clients)g->message="Stop GPS first";
        else if(g->fetch && g->read)g->mode=(g->mode+1)%3;
        break;
    case GP_SCENE:if(g->scene)g->scene(g->scenario+1);break;
    case GP_DISK:if(!(g->clients&GPS_LOG))g->volume^=1;break;
    case GP_NEXT:case GP_SAME_GROUP:gps_select_place(s,a);break;
    case GP_GROUP:gps_commit_place(*place,(g->group[g->index]+1)%GPS_GROUPS);break;
    case GP_SAVE:
        if(!eg_gps_qualified()){g->message="Fresh fix required";break;}
        if(v==GPS_POINTS){
            gps_place_t next=*place;next.point=eg_gps_point();
            gps_commit_place(next,g->group[g->index]);
        }else{
            gps_point_t old=*point;*point=eg_gps_point();
            e=gps_save();if(e)*point=old;else g->message=g->store?"Saved":"Saved in session";
        }
        break;
    case GP_COORD:case GP_SEARCH:case GP_NAME:{
        eg_keyboard_layout_request_t layout={.viewport={.width=s->w,.height=s->h},.font_width=6,.font_height=8,
            .input_methods=EG_KEYBOARD_TOUCH};
        eg_keyboard_request_t req={.workspace=g->work,.destination=g->name,
            .workspace_capacity=sizeof(g->work),.destination_capacity=sizeof(g->name),.maximum=a==GP_COORD?24:15};
        e=eg_keyboard_render_open(s->keys,s->modal,s->keyboard,s->router,&req,&layout);
        if(!e){g->editor=a;s->naming=true;}
        break;}
    case GP_CLEAR:
        if(v==GPS_POINTS)gps_commit_place((gps_place_t){0},0);
        else{
            bool history=g->history;gps_point_t old=*point;
            *point=(gps_point_t){0};
            if(v==GPS_HISTORY)g->history=false;
            e=gps_save();if(e){g->history=history;*point=old;}
        }
        eg_gps_request(GPS_FIND|GPS_NAV,false,s->now);g->following=false;break;
    case GP_RETAIN:{
        gps_point_t old=g->last;
        g->history=!g->history;if(!g->history)g->last=(gps_point_t){0};
        e=gps_save();if(e){g->history=!g->history;g->last=old;}
        break;}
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
    case GP_ROUTE_MODE:g->route=(g->route+1)%3;s->page=0;break;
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
#ifdef EG_GEO
    case GP_SYNC:g->sync_time=!g->sync_time;break;
    case GP_AID:case GP_BACKUP:case GP_RESTORE:
        if(!g->clients || !g->tx_mga || !g->assist || g->mode==1)g->message="Start wired GPS";
        else if(!geo.aid){
            geo.aid=a-GP_AID+1;geo.deadline=s->now+1000000;g->message="Pending";
        }
        break;
    case GP_CANCEL_AID:geo.aid=0;g->message="Cancelled";break;
    case GP_WPT_OUT:e=export_places(x);if(!e)g->message="Places exported";break;
    case GP_WPT_IN:e=import_places(x);if(!e)g->message="Places imported";break;
    case GP_INSTALL_MAP:
        g->message=geo_refresh(x,4,g->volume,true)?"Map installed":"Check staged map";break;
    case GP_REMOVE_MAP:
        if(x->stage || (geo.provider && g->volume==geo.volume))g->message="Close layer first";
        else e=eg_fs_remove(x->fs,disk_id(x,g->volume),"User/map.pmtiles");
        break;
    case GP_ARCHIVE:case GP_FOLDER:case GP_SPLIT:
        if(geo_refresh(x,a-GP_ARCHIVE+1,g->volume,true)){inspect_open(s,GPS_MAP_VIEW);return;}
        g->message="Tile unavailable";break;
    case GP_LAYERS:geo.overlay=!geo.overlay;break;
    case GP_TILE_OFF:geo_deactivate();break;
    case GP_TRIP:if(!g->count && !(g->clients&GPS_LOG))geo.trip=(geo.trip+1)%4;break;
    case GP_MAP_ENABLE:geo.no_map=!geo.no_map;if(geo.no_map)geo_deactivate();break;
    case GP_LOG_ENABLE:if(!(g->clients&GPS_LOG))geo.no_log=!geo.no_log;else g->message="Stop logger first";break;
    case GP_UNITS:geo.miles=!geo.miles;break;
    case GP_REMIND:geo.no_reminder=!geo.no_reminder;break;
#endif
    case GP_LOAD:e=map_load(x);if(!e){inspect_open(s,GPS_MAP_VIEW);return;}break;
    case GP_UNLOAD:g->pack_count=0;break;
    default:return;
    }
#ifdef EG_GEO
    if(a==GP_NEW || (e && !g->count && !(g->clients&GPS_LOG)))geo_track_free();
#endif
    if(e && !g->message)g->message=e==ESP_ERR_NOT_SUPPORTED?"Unsupported":"Operation failed";
    if(s->route==SH_MANAGE)m->message=g->message;
    s->services->value[SH_GPS]=g->power?!!g->clients:-1;
    changed(s);
}
static void gps_tick(eg_shell_t *s)
{
    eg_gps_t *g=&eg_gps;eg_managers_t *m=MAN(s);
    unsigned v=s->route==SH_MANAGE?m->view:0;
#ifdef EG_LOCK
    if(v==PRIVATE_VIEW)v=0;
#endif
    if(g->editor && !s->router->modal){
        unsigned action=g->editor;
        g->editor=0;s->naming=false;s->dirty=ALL_CELLS;
        if(v==GPS_POINTS && s->modal->result==EG_KEYBOARD_MODAL_CONFIRMED &&
           eg_managers_allowed(m,EG_REF_GPS)){
            gps_place_t next=g->places[g->index];
            if(action==GP_SEARCH)gps_select_place(s,action);
            else if(action==GP_COORD && !eg_gps_manual_point(g->name,&next.point))
                g->message="Invalid lat,lon";
            else{
                if(action==GP_NAME)memcpy(next.name,g->name,sizeof(next.name));
                gps_commit_place(next,g->group[g->index]);
            }
            m->message=g->message;
        }
        memset(g->name,0,sizeof(g->name));changed(s);
    }
    if(!eg_managers_allowed(m,EG_REF_GPS)){
        if(g->clients&GPS_LOG)gps_stop_log(s);
        eg_gps_off();
#ifdef EG_GEO
        if(!g->dirty)gps_shutdown();
        else geo_deactivate();
#endif
        if(v>=GPS_HOME)eg_shell_home(s);
        return;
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
    g->sat_limit=g->low?4:16;
    if(g->stream.count>g->sat_limit)g->stream.count=g->sat_limit;
    eg_gps_poll(s->now);
#ifdef EG_GEO
    if(g->history && g->last.utc.year)(void)eg_gps_history_age(s->now);
#endif
    if((g->clients&GPS_LOG) && g->dirty && !g->paused && !IX(s)->stage){
        if(track_sync(IX(s),false)){g->paused=true;g->message="Storage interrupted";}
    }
    if(g->history && eg_gps_qualified() && g->store && s->now>=g->checkpoint){
        g->checkpoint=s->now+300000000;if(gps_save())g->message="History write failed";
    }
#ifdef EG_GEO
    if(geo.aid){
        if(v!=GPS_ASSIST || !g->clients || s->sleeping || g->low || !g->tx_mga || !g->assist){
            geo.aid=0;g->message="Cancelled";
        }else if(s->now>=geo.deadline){
            geo.aid=0;g->message="Ack timeout";
        }else if(geo.aid<=3 && s->now+750000>=geo.deadline){
            int result=g->assist(geo.aid,s->now);
            geo.aid=result?0:4;
            g->message=result>0?"Verified":result<0?"Rejected":"Waiting for ACK";
        }
    }
    geo_poll(IX(s),v,s->sleeping,s->now);
#endif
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
