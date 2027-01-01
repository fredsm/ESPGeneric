/* One foreground tile plus lazily loaded neighbors. Read either side of a split through the
 * storage owner. No direct FAT, SD or host filesystem calls. */
typedef struct {
    eg_inspector_t *x;
    const char *path[2];
    uint64_t size[2];
    unsigned generation,volume;
} geo_input_t;
static bool geo_read(void *ctx,uint64_t offset,void *dest,size_t length)
{
    geo_input_t *in=ctx;
    eg_inspector_t *x=in->x;
    for(unsigned i=0;i<2 && length;i++){
        if(offset>=in->size[i]){offset-=in->size[i];continue;}
        if(x->stage || generation(x,in->volume)!=in->generation)return false;
        size_t n=length;
        if(n>in->size[i]-offset)n=in->size[i]-offset;
        eg_fs_handle_t h;
        if(eg_fs_open(x->fs,IX_OWNER,disk_id(x,in->volume),in->path[i],EG_FS_OPEN_READ,&h))return false;
        uint64_t at=0;size_t got=0;
        bool ok=offset<=INT64_MAX && (!offset || (!eg_fs_seek(x->fs,IX_OWNER,h,offset,EG_FS_SEEK_SET,&at) && at==offset)) &&
            !gps_read_record(x,h,dest,n,&got) && got==n;
        if(eg_fs_close(x->fs,IX_OWNER,h) || !ok)return false;
        dest=(uint8_t*)dest+n;length-=n;offset=0;
    }
    return !length && generation(x,in->volume)==in->generation;
}
/* One GPS grant. Recording keeps its reservation until the session is
 * cleared. Map tiles are discardable and may only use the remainder. */
static size_t geo_budget(void)
{
    eg_gps_t *g=&eg_gps;
    eg_memory_info_t m={0};
    eg_memory_snapshot(&m);
    eg_memory_pool_t pool=m.psram.free>m.internal.free?m.psram:m.internal;
    if(g->low || !g->memory.percent || g->memory.percent>100 ||
       g->memory.minimum>g->memory.maximum || pool.free<g->memory.minimum ||
       pool.largest_free<g->memory.minimum)return 0;
    size_t n=(pool.free/100)*g->memory.percent;
    if(n<g->memory.minimum)n=g->memory.minimum;
    if(n>g->memory.maximum)n=g->memory.maximum;
    if(n>pool.largest_free)n=pool.largest_free;
    return n;
}
static void geo_track_free(void)
{
    eg_gps_t *g=&eg_gps;
    if(g->track!=g->base)free(g->track);
    g->track=g->base;g->capacity=GPS_BASE_POINTS;geo.reserved=0;
}
static void geo_track_prepare(eg_inspector_t *x)
{
    eg_gps_t *g=&eg_gps;
    if(g->count || (g->clients&GPS_LOG))return;
    geo_release();geo_track_free();
    geo.grant=geo_budget();
    unsigned n=geo.grant/(4*sizeof(gps_point_t));
    if(n>GPS_MAX_POINTS)n=GPS_MAX_POINTS;
    while(n>GPS_BASE_POINTS){
        if(geo_space(x,4+n*sizeof(gps_record_t))){
            gps_point_t *data=calloc(n,sizeof(*data));
            if(data){
                g->track=data;g->capacity=n;geo.reserved=n*sizeof(*data);return;
            }
        }
        n/=2;
    }
    geo.cache.denied++;
}
static size_t geo_used(void)
{
    size_t n=geo.reserved+geo.cache.used;
    for(unsigned i=0;i<8;i++)n+=geo.nearby[i].used;
    return n;
}
static size_t geo_allowance(eg_inspector_t *x,geo_cache_t *c)
{
    if(!gps_chunk(x,1))return 0;
    geo.grant=geo_budget();
    size_t other=geo_used()-c->used;
    return other>=geo.grant?0:geo.grant-other;
}
static const int8_t offsets[8][2]={{1,0},{-1,0},{0,-1},{0,1},{1,1},{-1,-1},{1,-1},{-1,1}};
static bool geo_lookup(eg_inspector_t *x,unsigned provider,unsigned volume,bool change,unsigned neighbor)
{
    eg_gps_t *g=&eg_gps;
    geo_cache_t *c=neighbor?&geo.nearby[neighbor-1]:&geo.cache;
    unsigned rev=generation(x,volume);
    if(!provider || !rev || x->stage || geo.no_map || g->low)return false;
    if(!change && rev!=geo.generation){geo_deactivate();return false;}
    gps_point_t p=map_center();
    unsigned width=1u<<g->zoom;
    double world=256.*width;
    double px=(0.5+p.lon/3600000000.)*world+g->pan_x;
    double py=mercator(p.lat)*world+g->pan_y;
    if(py<0 || py>=world)return false;
    int col=(int)floor(px/256);
    unsigned tx=(unsigned)col&(width-1),ty=(unsigned)(py/256);
    if(neighbor){
        tx=(tx+offsets[neighbor-1][0])&(width-1);
        ty+=offsets[neighbor-1][1];
        if(ty>=width)return false;
    }
    if(!change && c->tile.pixels && c->tile.z==g->zoom && c->tile.x==tx && c->tile.y==ty)goto ready;
    if(!neighbor && !change)geo_neighbors_clear();
    c->limit=geo_allowance(x,c);
    if(!c->limit){c->denied++;return false;}
    char path[72],credit[24]={0};
    snprintf(path,sizeof(path),"User/tiles/%u/%u/%u.png",g->zoom,tx,ty);
    geo_input_t in={.x=x,.generation=rev,.volume=volume,.path={"User/map.txt",NULL}};
    eg_fs_info_t stat;
    uint8_t id=disk_id(x,volume);
    if(eg_fs_stat(x->fs,id,in.path[0],&stat) || !stat.size || stat.size>=sizeof(credit))return false;
    in.size[0]=stat.size;
    if(!geo_read(&in,0,credit,stat.size))return false;
    for(unsigned i=0;i<stat.size;i++)if(credit[i]<32 || credit[i]>126)return false;
    in.path[0]=provider==4?"User/incoming.pmtiles":provider==1?"User/map.pmtiles":provider==2?path:"User/map.pmtiles.001";
    if(provider==3)in.path[1]="User/map.pmtiles.002";
    for(unsigned i=0;i<2 && in.path[i];i++){
        if(eg_fs_stat(x->fs,id,in.path[i],&stat) || !stat.size || stat.size>INT64_MAX)return false;
        in.size[i]=stat.size;
    }
    if(provider==4){
        /* Stage on the same volume. Neither a failed decode nor a collision
         * may replace an installed archive or change the active viewport. */
        if(geo.provider || rev!=geo.install_rev || volume!=geo.install_volume ||
           !geo_space(x,0) || eg_fs_stat(x->fs,id,"User/map.pmtiles",&stat)!=ESP_ERR_NOT_FOUND)return false;
        geo_cache_t trial={.limit=c->limit};
        bool good=eg_geo_load(&trial,geo_read,&in,in.size[0],true,g->zoom,tx,ty);
        eg_geo_clear(&trial);
        return good && rev==generation(x,volume) &&
               !eg_fs_rename(x->fs,id,in.path[0],"User/map.pmtiles");
    }
    size_t other=geo_used()-c->used;
    c->peak=c->used;
    bool loaded=eg_geo_load(c,geo_read,&in,in.size[0]+in.size[1],provider!=2,g->zoom,tx,ty);
    if(other+c->peak>geo.high)geo.high=other+c->peak;
    if(!loaded)return false;
    if(neighbor){g->tiles++;return true;}
    geo_neighbors_clear();g->tiles=1;
    geo.min_zoom=c->tile.min_zoom;geo.max_zoom=c->tile.max_zoom;
    geo.provider=provider;geo.volume=volume;geo.generation=rev;
    memcpy(geo.attribution,credit,sizeof(credit));
ready:
    geo.left=col*256-(int)floor(px);geo.top=(int)(ty*256)-(int)floor(py);
    geo.visible=true;return true;
}
static bool geo_refresh(eg_inspector_t *x,unsigned provider,unsigned volume,bool change)
{
    return geo_lookup(x,provider,volume,change,0);
}
static void geo_poll(eg_inspector_t *x,unsigned view,bool sleeping,uint64_t now)
{
    if(geo.provider && generation(x,geo.volume)!=geo.generation)geo_deactivate();
    if(view!=GPS_MAP_VIEW || sleeping || eg_gps.low || geo.no_map){
        if(geo.cache.used)geo_release();
        return;
    }
    if(!geo.provider || (!geo.visible && now<geo.retry))return;
    if(geo_used()>geo_budget()){geo_release();geo.retry=now+1000000;return;}
    if(x->stage)return;
    if(!geo_refresh(x,geo.provider,geo.volume,false)){
        geo.visible=false;geo.retry=now+1000000;
    }else if(geo.scan<8){
        geo.scan++;
        (void)geo_lookup(x,geo.provider,geo.volume,false,geo.scan);
    }
}
static uint32_t geo_pixel(int x,int y,uint32_t background)
{
    x-=geo.left;y-=geo.top;
    const geo_tile_t *t=&geo.cache.tile;
    if(!geo.visible || x< -256 || y< -256 || x>=512 || y>=512)return background;
    if((unsigned)x>=256 || (unsigned)y>=256){
        static const uint8_t index[9]={5,2,6,1,0,0,7,3,4};
        unsigned i=index[(y+256)/256*3+(x+256)/256];
        t=&geo.nearby[i].tile;
        x-=256*offsets[i][0];y-=256*offsets[i][1];
    }
    if(!t->pixels)return background;
    uint8_t k=t->pixels[(unsigned)y*t->side/256*t->side+(unsigned)x*t->side/256];
    return ((uint32_t)(k&224)<<16)|((uint32_t)(k&28)<<11)|((k&3)*85);
}
