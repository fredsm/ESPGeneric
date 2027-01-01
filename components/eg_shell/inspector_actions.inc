static void inspect_directory(eg_shell_t *s)
{
    eg_inspector_t *x=IX(s);
    esp_err_t e=list_user(x,s->services->pressure?1:IX_PAGE);
    x->missing=e==ESP_ERR_NOT_FOUND && !strcmp(x->dir,IX_ROOT);
    inspect_open(s,DIRECTORY);
    if(e && !x->missing && generation(x,x->volume))MAN(s)->message="Browse failed";
    changed(s);
}
static void inspect_back(eg_shell_t *s)
{
    eg_managers_t *m=MAN(s);eg_inspector_t *x=IX(s);
    if(x->editor){x->editor=0;s->page=0;changed(s);return;}
    if(m->confirm){m->confirm=0;changed(s);return;}
    switch(m->view){
    case JOB:case HEALTH:case VOLUMES:x->pending=false;back(s);break;
    case PREVIEW:inspect_open(s,ENTRY);break;
    case ENTRY:inspect_directory(s);break;
    case DIRECTORY:{
        char *p=strrchr(x->dir,'/');
        if(!p)inspect_open(s,VOLUMES);
        else{*p=0;x->offset=0;inspect_directory(s);}
        break;}
    default:inspect_open(s,HEALTH);break;
    }
}
static void inspect_name(eg_shell_t *s)
{
    eg_inspector_t *x=IX(s);unsigned op=x->editor;x->editor=0;
    if(s->h>=100 && s->modal->result!=EG_KEYBOARD_MODAL_CONFIRMED){changed(s);return;}
    uint8_t id=disk_id(x,x->volume);
    char path[256];
    esp_err_t e=ESP_ERR_INVALID_ARG;
    if(current_media(x) && join_user(path,x->dir,x->name)){
        if(op==NEW_FILE)e=exact_io(x,id,path,true,NULL,0);
        else if(op==NEW_DIR)e=eg_fs_mkdir(x->fs,id,path);
        else if(op==NAME_FILE)e=eg_fs_rename(x->fs,id,x->path,path);
    }
    inspect_directory(s);
    MAN(s)->message=e?"Check name or access":"Saved";
    changed(s);
}
static void inspect_action(eg_shell_t *s,unsigned a,bool confirmed)
{
    eg_managers_t *m=MAN(s);eg_inspector_t *x=IX(s);
    uint8_t id=disk_id(x,x->volume);
#ifdef EG_GPS
#ifdef EG_GEO
    if(geo.provider && geo.volume==x->volume && (a==EJECT_DISK ||
       (m->view==ENTRY && (!strncmp(x->path,"User/map.",9) || !strncmp(x->path,"User/tiles",10)) &&
        (a==NAME_FILE || a==MOVE_FILE || a==DELETE_FILE)))){
        m->message="Close tile layer";changed(s);return;
    }
    const char *record_path=trips[geo.trip];
#else
    const char *record_path="User/track.egt";
#endif
    if((eg_gps.clients&GPS_LOG) && eg_gps.volume==x->volume &&
       (a==EJECT_DISK || (m->view==ENTRY && !strcmp(x->path,record_path) &&
        (a==NAME_FILE || a==MOVE_FILE || a==DELETE_FILE || a==COPY_FILE)))){
        m->message="Stop recording first";changed(s);return;
    }
#endif
    if(!confirmed && (a==DELETE_FILE || a==EJECT_DISK || a==CLEAR_BOOTS || a==PASTE_FILE ||
        a==EXPORT_FLASH || a==EXPORT_SD || a==DISCARD_TEMP)){
        m->confirm=a;changed(s);return;
    }
    if(m->view>=DIRECTORY && m->view!=JOB && a!=MOUNT_DISK && a!=RELOAD_FILES && !current_media(x)){
        x->pending=false;inspect_open(s,VOLUMES);return;
    }
    if(a>=ENTRY_FIRST && a<=ENTRY_LAST){
        unsigned i=a-ENTRY_FIRST;
        if(i<x->count && join_user(x->path,x->dir,x->page[i].name)){
            x->selected=x->page[i].info;inspect_open(s,ENTRY);return;
        }
        m->message="Path too long";changed(s);return;
    }
    esp_err_t e=ESP_OK;
    switch(a){
    case 241:x->edit[0]=(x->edit[0]+1)%(sizeof(letters)-1);break;
    case 242:{
        size_t n=strlen(x->name);
        if(n<sizeof(x->name)-1){x->name[n]=letters[(unsigned)x->edit[0]];x->name[n+1]=0;}
        break;}
    case 243:if(*x->name)x->name[strlen(x->name)-1]=0;break;
    case 244:inspect_name(s);return;
    case MEMORY_OPEN:case TASK_OPEN:case EVENT_OPEN:case BOOT_OPEN:case REPORT_OPEN:
        inspect_open(s,MEMORY+a-MEMORY_OPEN);return;
    case FREEZE:x->paused=!x->paused;break;
    case RESAMPLE:case BASELINE:sample_health(s,a==BASELINE);break;
    case CLEAR_BOOTS:{
        eg_boot_log_t log={.version=1,.boots=x->log.boots};
        if(x->save)e=x->save(&log);
        if(!e)x->log=log;
        break;}
    case EXPORT_FLASH:case EXPORT_SD:{
        if(!inspect_allowed(s,EG_REF_FILES))return;
        int n=snprintf(x->report,sizeof(x->report),"reset=%u\ninternal_free=%u\npsram_free=%u\ndropped=%u\n",
            x->reset,(unsigned)x->heap.internal.free,(unsigned)x->heap.psram.free,x->drops);
        e=exchange(x,a==EXPORT_SD,"User/diagnostics.txt",true,x->report,n);
        if(!e)m->message="Report saved";
        break;}
    case FLASH_OPEN:case SD_OPEN:
        if(!inspect_allowed(s,EG_REF_FILES))return;
        if(x->stage){inspect_open(s,JOB);return;}
        x->volume=a==SD_OPEN;x->offset=x->filter=0;strcpy(x->dir,IX_ROOT);
        inspect_directory(s);return;
    case MOUNT_DISK:
        e=eg_storage_mount(x->fs,id,true);
        if(!e){inspect_directory(s);return;}
        break;
    case EJECT_DISK:
        e=eg_storage_unmount(x->fs,id);
        if(!e){x->pending=false;inspect_open(s,VOLUMES);return;}
        break;
    case CREATE_ROOT:e=eg_fs_mkdir(x->fs,id,IX_ROOT);if(!e){inspect_directory(s);return;}break;
    case MORE_FILES:x->offset+=x->count;inspect_directory(s);return;
    case FILTER_FILES:x->filter=(x->filter+1)%3;x->offset=0;inspect_directory(s);return;
    case SORT_FILES:x->sort=!x->sort;inspect_directory(s);return;
    case RELOAD_FILES:case FIRST_FILES:x->offset=0;inspect_directory(s);return;
    case VIEW_FILE:
        if(x->selected.kind==EG_FS_DIRECTORY){
            strcpy(x->dir,x->path);x->offset=x->filter=0;inspect_directory(s);return;
        }
        x->hex=false;x->position=0;
        e=read_preview(x);if(!e){inspect_open(s,PREVIEW);return;}break;
    case HEX_VIEW:case PREV_BYTES:case NEXT_BYTES:{
        unsigned step=x->hex?24:72;
        if(a==HEX_VIEW){x->hex=!x->hex;x->position=0;}
        else if(a==NEXT_BYTES)x->position+=step;
        else x->position=x->position>=step?x->position-step:0;
        e=read_preview(x);s->page=0;break;}
    case NEW_FILE:case NEW_DIR:case NAME_FILE:{
        if(s->h<100){x->editor=a;x->edit[0]=x->name[0]=0;s->page=0;break;}
        eg_keyboard_layout_request_t v={.viewport={.width=s->w,.height=s->h},.font_width=6,.font_height=8,
            .input_methods=EG_KEYBOARD_TOUCH};
        eg_keyboard_request_t r={.workspace=x->edit,.destination=x->name,
            .workspace_capacity=sizeof(x->edit),.destination_capacity=sizeof(x->name),.maximum=sizeof(x->name)-1};
        e=eg_keyboard_render_open(s->keys,s->modal,s->keyboard,s->router,&r,&v);
        if(!e){x->editor=a;s->naming=true;}
        break;}
    case DELETE_FILE:
        e=eg_fs_remove(x->fs,id,x->path);
        if(!e){x->offset=0;inspect_directory(s);return;}
        break;
    case DISCARD_TEMP:{
        if(!x->orphan)return;
        e=eg_fs_remove(x->fs,id,x->temp);
        if(!e){inspect_directory(s);return;}
        break;}
    case COPY_FILE:case MOVE_FILE:
        strcpy(x->from,x->path);x->source_volume=x->volume;x->source_generation=x->generation;
        x->source_revision=x->revision;x->length=x->selected.size;x->move=a==MOVE_FILE;
        x->pending=true;inspect_open(s,VOLUMES);return;
    case PASTE_FILE:
        if(!x->pending || x->source_revision!=x->revision){m->message="Select file again";break;}
        x->result=start_job(x);
        if(!x->result){inspect_open(s,JOB);return;}
        x->pending=false;inspect_open(s,VOLUMES);return;
    case CANCEL_JOB:eg_inspector_stop(x);inspect_open(s,VOLUMES);return;
    default:return;
    }
    if(e)m->message="Check access or space";
    changed(s);
}
static void inspect_poll(eg_shell_t *s)
{
    eg_inspector_t *x=IX(s);eg_managers_t *m=MAN(s);
    bool active=s->route==SH_MANAGE && m->view>=HEALTH && m->view<=JOB;
    if(active && m->view==JOB && !x->stage){inspect_open(s,VOLUMES);return;}
    if(x->stage){
        if(!eg_managers_allowed(m,EG_REF_FILES))eg_inspector_stop(x);
        else poll_job(x,s->services->pressure);
        if(!x->stage && s->route==SH_HOME)eg_shell_refresh(s);
        if(active && m->view==JOB){
            if(!x->stage)inspect_open(s,VOLUMES);
            else eg_shell_refresh(s);
        }
    }
    if(!active || s->router->modal)return;
    if(!inspect_allowed(s,m->view>=VOLUMES?EG_REF_FILES:EG_REF_DIAGNOSTICS)){eg_shell_home(s);return;}
    if(m->view<=EVENTS && !s->sleeping && !x->paused &&
       s->now-x->sampled>=(s->services->pressure || s->services->value[SH_POWER]>0?5000000u:1000000u)){
        sample_health(s,false);eg_shell_refresh(s);
    }
}
void eg_inspector_event(const eg_event_t *e,void *ctx)
{
    eg_inspector_t *x=ctx;
    x->recent[x->event_count++%IX_HISTORY]=*e;
}
