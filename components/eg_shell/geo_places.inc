/* A bounded GPX 1.1 waypoint subset. Import into a draft and commit only
 * after the final closing tag and successful close. Unknown markup fails. */
#define PLACES_FILE "User/places.gpx"
static const char places_head[]="<gpx version=\"1.1\" creator=\"ESPGeneric\" xmlns=\"http://www.topografix.com/GPX/1/1\">";
static bool geo_space(eg_inspector_t *x,size_t need)
{
    unsigned i=disk_index(x,eg_gps.volume);
    if(!generation(x,eg_gps.volume) || x->fs->busy || !x->fs->volumes[i].writable)return false;
    const eg_storage_provider_t *p=x->fs->providers+i;
    if(!p->filesystem || !p->filesystem->space)return false;
    uint64_t total,avail,quota;
    x->fs->busy=true;
    esp_err_t e=p->filesystem->space(p->context,&total,&avail,&quota);
    x->fs->busy=false;
    return !e && quota>=need && avail>=need+512;
}
static esp_err_t export_places(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    eg_fs_handle_t h;eg_fs_info_t info;
    unsigned count=0;
    for(unsigned i=0;i<GPS_PLACES;i++)if(g->places[i].name[0])count++;
    uint8_t id=disk_id(x,g->volume);
    if(!count || !geo_space(x,count*280+96) || eg_fs_stat(x->fs,id,PLACES_FILE,&info)!=ESP_ERR_NOT_FOUND ||
       gps_begin_file(x,IX_ROOT IX_TEMP,&h))return ESP_FAIL;
    esp_err_t e=gps_write(x,h,places_head,strlen(places_head));
    for(unsigned i=0;!e && i<GPS_PLACES;i++){
        gps_place_t *w=&g->places[i];
        if(!w->name[0])continue;
        char lat[20],lon[20],stamp[64]="",name[80]={0};
        gps_coord(lat,sizeof(lat),w->point.lat);gps_coord(lon,sizeof(lon),w->point.lon);
        char *dest=name;
        for(const char *p=w->name;*p;p++){
            const char *entity=*p=='&'?"&amp;":*p=='<'?"&lt;":*p=='>'?"&gt;":NULL;
            if(entity){memcpy(dest,entity,strlen(entity));dest+=strlen(entity);}
            else *dest++=*p;
        }
        if(w->point.utc.year){
            eg_utc_t t=w->point.utc;
            snprintf(stamp,sizeof stamp,"<time>%04u-%02u-%02uT%02u:%02u:%02u.%03uZ</time>",
                t.year,t.month,t.day,t.hour,t.minute,t.second,t.millisecond);
        }
        int n=snprintf((char*)x->data,sizeof x->data,
            "\n<wpt lat=\"%s\" lon=\"%s\">%s<name>%s</name><type>%s</type></wpt>",
            lat,lon,stamp,name,group_names[g->group[i]]);
        e=n<0 || n>=(int)sizeof x->data?ESP_FAIL:gps_write(x,h,x->data,n);
    }
    if(!e)e=gps_write(x,h,"\n</gpx>",7);
    if(eg_fs_close(x->fs,IX_OWNER,h))return ESP_FAIL;
    if(!e)e=eg_fs_rename(x->fs,id,IX_ROOT IX_TEMP,PLACES_FILE);
    if(e)eg_fs_remove(x->fs,id,IX_ROOT IX_TEMP);
    return e;
}
static bool decode_place(char *s,gps_place_t *w,uint8_t *group)
{
    if(strncmp(s,"<wpt lat=\"",10))return false;
    s+=10;
    char *lat=gps_until(&s,"\" lon=\"");
    char *lon=gps_until(&s,"\">");
    if(!lat || !lon)return false;
    if(!strncmp(s,"<time>",6)){
        s+=6;
        if(!eg_gps_parse_point(lat,lon,NULL,gps_until(&s,"</time>"),&w->point))return false;
    }else{
        char pair[26];
        int n=snprintf(pair,sizeof pair,"%s,%s",lat,lon);
        if(n<0 || n>=(int)sizeof pair || !eg_gps_manual_point(pair,&w->point))return false;
    }
    if(strncmp(s,"<name>",6))return false;
    s+=6;
    char *name=gps_until(&s,"</name><type>");
    char *type=gps_until(&s,"</type></wpt>");
    if(!name || !*name || !type || *s)return false;
    unsigned n=0;
    while(*name){
        if(n>=15 || *name<32 || (unsigned char)*name>126 || *name=='<')return false;
        if(!strncmp(name,"&amp;",5)){w->name[n++]='&';name+=5;}
        else if(!strncmp(name,"&lt;",4)){w->name[n++]='<';name+=4;}
        else if(!strncmp(name,"&gt;",4)){w->name[n++]='>';name+=4;}
        else if(*name=='&')return false;
        else w->name[n++]=*name++;
    }
    for(unsigned i=0;i<GPS_GROUPS;i++)if(!strcmp(group_names[i],type)){*group=i;return true;}
    return false;
}
static esp_err_t import_places(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    uint8_t id=disk_id(x,g->volume);
    eg_fs_info_t info;eg_fs_handle_t h;
    if(x->stage || eg_fs_stat(x->fs,id,PLACES_FILE,&info) || info.size>2048 ||
       eg_fs_open(x->fs,IX_OWNER,id,PLACES_FILE,EG_FS_OPEN_READ,&h))return ESP_FAIL;
    gps_place_t draft[GPS_PLACES]={0};uint8_t groups[GPS_PLACES]={0};
    unsigned count=0,len=0,lines=0;
    char *s=(char*)x->data;
    bool ok=false;
    for(;;){
        size_t n=0,chunk=gps_chunk(x,sizeof(x->verify));
        if(!chunk || eg_fs_read(x->fs,IX_OWNER,h,x->verify,chunk,&n))break;
        if(!n){s[len]=0;ok=count && !strcmp(s,"</gpx>");break;}
        for(size_t i=0;i<n;i++){
            char c=x->verify[i];
            if(!c || len>=sizeof(x->data)-1)goto done;
            if(c=='\r')continue;
            if(c!='\n'){s[len++]=c;continue;}
            s[len]=0;len=0;
            if(!lines++){if(strcmp(s,places_head))goto done;continue;}
            if(count==GPS_PLACES || !decode_place(s,&draft[count],&groups[count]))goto done;
            for(unsigned j=0;j<count;j++)if(groups[j]==groups[count] && !strcmp(draft[j].name,draft[count].name))goto done;
            count++;
        }
    }
done:
    if(eg_fs_close(x->fs,IX_OWNER,h) || !ok)return ESP_FAIL;
    gps_place_t prior[GPS_PLACES];uint8_t old[GPS_PLACES];
    memcpy(prior,g->places,sizeof prior);memcpy(old,g->group,sizeof old);
    memcpy(g->places,draft,sizeof draft);memcpy(g->group,groups,sizeof groups);
    if(gps_save()){
        memcpy(g->places,prior,sizeof prior);memcpy(g->group,old,sizeof old);
        return ESP_FAIL;
    }
    eg_gps_request(GPS_NAV,false,0);g->following=false;g->index=0;
    return ESP_OK;
}
