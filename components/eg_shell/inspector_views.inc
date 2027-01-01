/* Callisto 38e51cb memory_details_data.h and diagnostics_manager.h,
 * adapted for two independent heaps and the packet renderer.
 * License in simulator/CALLISTO-LICENSE.txt. */
enum { HEALTH=11,MEMORY,TASKS,EVENTS,BOOTS,REPORT,VOLUMES,DIRECTORY,ENTRY,PREVIEW,JOB };
enum { MEMORY_OPEN=200,TASK_OPEN,EVENT_OPEN,BOOT_OPEN,REPORT_OPEN,FREEZE,RESAMPLE,
       BASELINE,CLEAR_BOOTS,FLASH_OPEN,SD_OPEN,ENTRY_FIRST,ENTRY_LAST=214,
       MORE_FILES,FIRST_FILES,SORT_FILES,FILTER_FILES,NEW_FILE,NEW_DIR,NAME_FILE,
       DELETE_FILE,VIEW_FILE,HEX_VIEW,PREV_BYTES,NEXT_BYTES,COPY_FILE,MOVE_FILE,
       PASTE_FILE,CANCEL_JOB,MOUNT_DISK,EJECT_DISK,CREATE_ROOT,EXPORT_FLASH,
       EXPORT_SD,LAYOUT_DISK,LAYOUT_SLOT,RELOAD_FILES,JOB_OPEN,DISCARD_TEMP };
#define IX(s) ((s)->services->inspector)
static const char letters[]="abcdefghijklmnopqrstuvwxyz0123456789-_.";
static bool inspect_allowed(eg_shell_t *s,uint16_t id)
{
    for(unsigned i=0;i<eg_tools_count(tools(s));i++)
        if(item(s,i)->id==id)return ready(s,i) && !hidden(s,i);
    return false;
}
static void sample_health(eg_shell_t *s,bool baseline)
{
    eg_inspector_t *x=IX(s);
    if(x->sample)x->sample();
    eg_memory_snapshot(&x->heap);
    if(baseline)x->base=x->heap;
    x->queued=x->events->count;x->drops=x->events->dropped;
    if(x->queued>x->peak)x->peak=x->queued;
    x->history[x->samples++%IX_HISTORY]=x->heap.internal.free;
    x->pressure=s->services->pressure;
    x->sampled=s->now;
}
static void inspect_open(eg_shell_t *s,unsigned v)
{
    eg_managers_t *m=MAN(s);
    m->confirm=0;m->message=NULL;m->view=v;s->page=0;
    if(v==HEALTH){IX(s)->paused=false;sample_health(s,true);}
    if(v==VOLUMES && IX(s)->stage)m->view=JOB;
    changed(s);
}
static bool inspect_launch(eg_shell_t *s,uint16_t id)
{
#ifdef EG_LOCK
    if(id==EG_REF_VAULT || id==EG_REF_WALLET){
        if(inspect_allowed(s,id))private_open(s,id==EG_REF_VAULT?PRIV_VAULT:PRIV_WALLET);
        return true;
    }
#endif
#ifdef EG_GPS
    if(id==EG_REF_GPS){
        if(!inspect_allowed(s,id))return true;
        for(unsigned i=0;i<eg_tools_count(tools(s));i++)if(item(s,i)->id==id)record(s,i);
        eg_managers_cancel(MAN(s));MAN(s)->view=HUB;
        push(s,SH_MANAGE);inspect_open(s,22);return true;
    }
#endif
    if(id!=EG_REF_DIAGNOSTICS && id!=EG_REF_FILES)return false;
    if(!inspect_allowed(s,id))return true;
    for(unsigned i=0;i<eg_tools_count(tools(s));i++)if(item(s,i)->id==id)record(s,i);
    eg_managers_cancel(MAN(s));
    IX(s)->editor=0;
    IX(s)->pending=false;
    /* Set view before composing the first frame. */
    MAN(s)->view=HUB;
    push(s,SH_MANAGE);
    inspect_open(s,id==EG_REF_FILES?VOLUMES:HEALTH);
    return true;
}
static void region_rows(menu_t *p,const char *name,eg_memory_pool_t r,eg_memory_pool_t b)
{
    row(p,0,SH_BLUE,"%s  %u KiB",name,(unsigned)(r.total/1024));
    if(!r.total){row(p,0,SH_DIM,"No registered heap");return;}
    if(r.free>r.total || r.largest_free>r.free){row(p,0,SH_DANGER,"Invalid sample");return;}
    row(p,0,SH_CARD,"Used %u B",(unsigned)(r.total-r.free));
    row(p,0,SH_TEAL,"Free %u B",(unsigned)r.free);
    row(p,0,SH_CARD,"Low %u B",(unsigned)r.minimum_free);
    row(p,0,SH_CARD,"Largest %u B",(unsigned)r.largest_free);
    if(r.free)row(p,0,SH_CARD,"Est. fragmented %u%%",(unsigned)((uint64_t)(r.free-r.largest_free)*100/r.free));
    else row(p,0,SH_DANGER,"Exhausted");
    row(p,0,SH_CARD,"Free change %+lld",(long long)r.free-(long long)b.free);
}
static void inspect_draw(menu_t *menu)
{
    eg_shell_t *s=menu->s;eg_inspector_t *x=IX(s);
    unsigned v=MAN(s)->view;
    bool files=inspect_allowed(s,EG_REF_FILES);
    const eg_volume_status_t *status=eg_storage_status(x->fs,disk_id(x,x->volume));
#define I(...) row(menu,__VA_ARGS__)
    if(x->editor && s->h<100){
        I(241,SH_BLUE,"Next letter [%c]",letters[(unsigned)x->edit[0]]);
        I(242,SH_TEAL,"Add %c",letters[(unsigned)x->edit[0]]);
        I(243,SH_CARD,"Erase");
        I(244,SH_TEAL,"Save %.14s",x->name);
        return;
    }
    switch(v){
    case HEALTH:
        I(MEMORY_OPEN,SH_TEAL,"Memory Details");
        I(TASK_OPEN,SH_BLUE,"Tasks & Resources");
        I(EVENT_OPEN,SH_CARD,"Events");
        I(BOOT_OPEN,SH_CARD,"Crash History");
        I(REPORT_OPEN,SH_CARD,"Diagnostic report");
        I(0,SH_BLUE,"%s",MAN(s)->io.board);
        I(0,SH_CARD,"%s",x->build);
        I(0,SH_CARD,"Up %llu s  Reset %u",(unsigned long long)(x->sampled/1000000),x->reset);
        I(0,x->pressure?SH_DANGER:SH_CARD,"%s",x->pressure?"Memory pressure":"Pressure normal");
        I(0,SH_CARD,"Free RAM %u KiB",(unsigned)(x->heap.internal.free/1024));
        I(0,SH_CARD,"Saving %s",s->services->value[SH_POWER]<0?"unknown":s->services->value[SH_POWER]?"on":"off");
        I(files?FLASH_OPEN:0,SH_BLUE,"Flash %s",disk_state(x,0));
        I(files?SD_OPEN:0,SH_BLUE,"SD %s",disk_state(x,1));
        break;
    case MEMORY:
        I(BASELINE,SH_BLUE,"Set baseline");
        region_rows(menu,"Internal",x->heap.internal,x->base.internal);
        if(x->installed==UINT_MAX)I(0,SH_DIM,"PSRAM unknown");
        else I(0,SH_CARD,"Installed %u MiB",x->installed);
        I(0,SH_CARD,"Enabled %u MiB",x->enabled);
        if(x->faults)I(0,SH_DANGER,"Capacity fault %x",x->faults);
        region_rows(menu,"PSRAM",x->heap.psram,x->base.psram);
        if(x->monitored){
            for(unsigned i=0;i<2;i++){
                eg_memory_pool_t r=i?x->heap.psram:x->heap.internal;
                if(!r.total)continue;
                I(0,SH_BLUE,"%s owners %u",i?"PSRAM":"RAM",(unsigned)x->owners[i]);
                I(0,SH_CARD,"Tracked %u B",(unsigned)x->tracked[i]);
                if(r.total>=r.free && r.total-r.free>=x->tracked[i])
                    I(0,SH_CARD,"Other %u B",(unsigned)(r.total-r.free-x->tracked[i]));
            }
            I(0,SH_CARD,"Refusals %u",(unsigned)x->refusals);
            I(0,SH_CARD,"Recoveries %u",(unsigned)x->recoveries);
            if(x->reason&1)I(0,SH_DANGER,"Free memory low");
            if(x->reason&2)I(0,SH_DANGER,"Largest block low");
        }else I(0,SH_DIM,"Owners unavailable");
        I(TASK_OPEN,SH_BLUE,"Transfer budget");
        for(unsigned i=0;i<IX_HISTORY && i<x->samples;i++)
            I(0,SH_DIM,"RAM -%u  %u B",i,x->history[(x->samples-1-i)%IX_HISTORY]);
        break;
    case TASKS:{
#ifdef EG_GPS
        I(0,SH_BLUE,"GPS clients 0x%x",eg_gps.clients);
#ifdef EG_GEO
        I(0,SH_CARD,"GPS peak %u B",(unsigned)geo.high);
        I(0,SH_CARD,"GPS grant %u B",(unsigned)geo.grant);
        I(0,SH_CARD,"Track RAM %u B",(unsigned)geo.reserved);
        I(0,SH_CARD,"Tiles %u",eg_gps.tiles);
        I(0,SH_CARD,"Denied %u",geo.cache.denied);
        I(0,SH_CARD,"Tile errors %u",geo.cache.errors);
#endif
        I(0,SH_CARD,"GPS gaps %u",eg_gps.gaps);
        I(0,SH_CARD,"GPS state %u B",(unsigned)sizeof(eg_gps));
#endif
        eg_tool_status_t t;
        for(unsigned i=0;i<2;i++){
            bool found=eg_tools_status(tools(s),i!=0,&t);
            I(0,SH_CARD,"%s tool %u",i?"Background":"Foreground",found?t.id:0);
        }
        if(x->stack)I(0,SH_CARD,"UI stack low %u B",x->stack);
        else I(0,SH_DIM,"Stack unavailable");
        I(0,SH_CARD,"Queue peak %u/%u",x->peak,EG_EVENT_CAPACITY);
        I(0,SH_CARD,"Dropped %u",x->drops);
        I(0,SH_BLUE,"File transfers");
        I(0,SH_CARD,"Min %u Max %u",x->transfer_min,x->transfer_max);
        I(0,SH_CARD,"%u%% of %u B",x->percent,EG_FS_IO_MAX);
        size_t grant=x->grant(x->pressure);
        I(0,SH_CARD,"Chunk %u B",(unsigned)(grant>sizeof(x->data)?sizeof(x->data):grant));
        I(0,SH_CARD,"Inspector %u B",(unsigned)sizeof(*x));
        I(0,SH_DIM,"CPU unavailable");
        break;}
    case EVENTS:
        I(0,SH_CARD,"Queued %u of %u",x->queued,EG_EVENT_CAPACITY);
        I(0,SH_CARD,"Drops %u",x->drops);
        if(!x->event_count)I(0,SH_DIM,"No recent events");
        for(unsigned i=0;i<IX_HISTORY && i<x->event_count;i++){
            eg_event_t *e=x->recent+(x->event_count-1-i)%IX_HISTORY;
            I(0,SH_CARD,"Type %u  Source %u",e->type,e->source);
            I(0,SH_DIM,"State %u  %ld",e->detail,(long)e->value);
        }
        break;
    case BOOTS:
        I(0,SH_CARD,"Boots %lu",(unsigned long)x->log.boots);
        I(0,SH_CARD,"Crashes %lu",(unsigned long)x->log.crashes);
        for(unsigned i=0;i<4 && x->log.reason[i];i++)I(0,SH_DANGER,"Reset code %lu",(unsigned long)x->log.reason[i]);
        if(!x->persistent)I(0,SH_DIM,"Session only");
        I(CLEAR_BOOTS,SH_DANGER,"Clear crash history");
        break;
    case REPORT:
        I(0,SH_BLUE,"diagnostics.txt");
        I(0,SH_CARD,"Reset %u",x->reset);
        I(0,SH_CARD,"RAM free %u",(unsigned)x->heap.internal.free);
        I(0,SH_CARD,"PSRAM free %u",(unsigned)x->heap.psram.free);
        I(0,SH_CARD,"Drops %u",x->drops);
        if(files){I(EXPORT_FLASH,SH_TEAL,"Save internal");I(EXPORT_SD,SH_BLUE,"Save SD");}
        break;
    case VOLUMES:
        I(FLASH_OPEN,SH_TEAL,"Internal storage");
        I(0,SH_DIM,"%s",disk_state(x,0));
        I(SD_OPEN,SH_BLUE,"SD card");
        I(0,SH_DIM,"%s",disk_state(x,1));
        if(x->pending)I(CANCEL_JOB,SH_DANGER,"Cancel selection");
        if(x->result)I(0,SH_CARD,"%s",x->result);
        break;
    case DIRECTORY:
        I(RELOAD_FILES,SH_BLUE,"%s / %s",x->volume?"SD":"Flash",strrchr(x->dir,'/')?strrchr(x->dir,'/')+1:x->dir);
        if(!status || !current_media(x)){
            I(0,SH_DIM,"%s",disk_state(x,x->volume));
            if(status && status->state==EG_VOLUME_UNMOUNTED)I(MOUNT_DISK,SH_TEAL,"Mount");
            break;
        }
        if(x->pending)I(PASTE_FILE,SH_TEAL,x->move?"Move here":"Copy here");
        for(unsigned i=0;i<x->count;i++)I(ENTRY_FIRST+i,x->page[i].info.kind==EG_FS_DIRECTORY?SH_BLUE:SH_CARD,
            "%s%s",x->page[i].info.kind==EG_FS_DIRECTORY?"> ":"",x->page[i].name);
        if(!x->count)I(0,SH_DIM,"No entries");
        if(x->more)I(MORE_FILES,SH_TEAL,"More files");
        if(x->offset)I(FIRST_FILES,SH_BLUE,"First page");
        I(SORT_FILES,SH_CARD,x->sort?"Page order A-Z":"Provider order");
        I(FILTER_FILES,SH_CARD,"Show %s",!x->filter?"all":x->filter==1?"files":"folders");
        if(status->writable){
            if(x->missing)I(CREATE_ROOT,SH_TEAL,"Create User folder");
            else{
                I(NEW_FILE,SH_BLUE,"New file");I(NEW_DIR,SH_BLUE,"New folder");
                if(x->orphan)I(DISCARD_TEMP,SH_DANGER,"Delete .egcopy.tmp");
            }
        }
        I(0,SH_DIM,"%s",disk_state(x,x->volume));
        if(x->known){
            I(0,SH_CARD,"Total %llu KiB",(unsigned long long)(x->total/1024));
            I(0,SH_CARD,"Used %llu KiB",(unsigned long long)((x->total-x->available)/1024));
            I(0,SH_CARD,"Free %llu KiB",(unsigned long long)(x->available/1024));
            I(0,SH_CARD,"Writable %llu KiB",(unsigned long long)(x->quota/1024));
        }else I(0,SH_DIM,"Space unavailable");
        if(x->volume)I(EJECT_DISK,SH_DANGER,"Eject SD");
        break;
    case ENTRY:
        I(0,SH_BLUE,"%s",strrchr(x->path,'/')+1);
        if(x->selected.kind==EG_FS_FILE){
            I(0,SH_DIM,"%llu bytes",(unsigned long long)x->selected.size);
            I(VIEW_FILE,SH_TEAL,"Preview");
            I(COPY_FILE,SH_BLUE,"Copy to...");
            I(MOVE_FILE,SH_CARD,"Move to...");
        }else I(VIEW_FILE,SH_TEAL,"Open folder");
        I(NAME_FILE,SH_CARD,"Rename");I(DELETE_FILE,SH_DANGER,"Delete");
        break;
    case PREVIEW:
        I(HEX_VIEW,SH_BLUE,"%s  @%llu",x->hex?"Hex":"Text",(unsigned long long)x->position);
        if(!x->preview[0])I(0,SH_DIM,"Empty file");
        for(unsigned i=0;i<strlen(x->preview);i+=18)I(0,SH_CARD,"%.18s",x->preview+i);
        if(x->position)I(PREV_BYTES,SH_CARD,"Previous");
        if(x->more)I(NEXT_BYTES,SH_TEAL,"Next bytes");
        break;
    case JOB:
        I(0,SH_BLUE,"%s",x->stage==2?"Verifying":"Copying");
        I(0,SH_CARD,"%llu / %llu",(unsigned long long)x->position,(unsigned long long)x->length);
        if(s->services->pressure)I(0,SH_DANGER,"Paused: pressure");
        I(CANCEL_JOB,SH_DANGER,"Cancel transfer");
        break;
    }
    if(v<=EVENTS){I(FREEZE,SH_BLUE,x->paused?"Resume samples":"Pause samples");I(RESAMPLE,SH_CARD,"Sample now");}
#undef I
}
