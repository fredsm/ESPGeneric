/* Bounded north-up scene. Mercator projection adapted from Callisto
 * src/map_geometry.h 38e51cb. All scratch belongs to the shell owner. */
typedef struct {int16_t x,y;uint8_t color,radius;} gps_marker_t;
static struct {
    gps_marker_t marks[GPS_BASE_POINTS+40];
    unsigned count;
    bool sky;
    double cx,cy,world;
} scene;
static double mercator(int32_t lat)
{
    double degrees=fmax(-85.05112878,fmin(85.05112878,lat/1e7));
    return (1-asinh(tan(degrees*0.017453292519943295))/3.141592653589793)/2;
}
static void gps_mark(int32_t lat,int32_t lon,unsigned color_code,unsigned size)
{
    double dx=remainder(lon/3600000000.-scene.cx,1.)*scene.world-eg_gps.pan_x;
    double dy=(mercator(lat)-scene.cy)*scene.world-eg_gps.pan_y;
    if(scene.count<sizeof(scene.marks)/sizeof(*scene.marks))
        scene.marks[scene.count++]=(gps_marker_t){(int16_t)fmax(-30000,fmin(30000,dx)),
            (int16_t)fmax(-30000,fmin(30000,dy)),color_code,size};
}
static void gps_prepare(bool sky,int radius)
{
    eg_gps_t *g=&eg_gps;scene.sky=sky;scene.count=0;
    if(sky){
        for(unsigned i=0;i<g->stream.count;i++){
            gps_sat_t p=g->stream.sky[i];double angle=p.azimuth*0.017453292519943295;
            double r=radius*(90-p.elevation)/90.;
            scene.marks[scene.count++]=(gps_marker_t){(int16_t)(r*sin(angle)),(int16_t)(-r*cos(angle)),
                p.signal>=35?3:4,radius<40?2:5};
        }
        return;
    }
#ifdef EG_GEO
    gps_point_t center=map_center();
#else
    gps_point_t center=g->fresh?eg_gps_point():g->count?g->track[g->cursor]:g->last;
    if(!center.utc.year && g->pack_count){center.lat=g->pack[0].lat;center.lon=g->pack[0].lon;}
    #endif
    scene.world=ldexp(256.,g->zoom);scene.cx=center.lon/3600000000.;scene.cy=mercator(center.lat);
    for(unsigned i=0;i<g->pack_count;i++)gps_mark(g->pack[i].lat,g->pack[i].lon,2,0);
    unsigned samples=g->count>GPS_BASE_POINTS?GPS_BASE_POINTS:g->count;
    for(unsigned j=0;j<samples;j++){
        unsigned i=samples>1?j*(g->count-1)/(samples-1):0;
        gps_mark(g->track[i].lat,g->track[i].lon,3,i==g->cursor?5:2);
    }
    if(samples<g->count)gps_mark(g->track[g->cursor].lat,g->track[g->cursor].lon,3,5);
    for(unsigned i=0;i<GPS_PLACES;i++)if(eg_gps_place_valid(&g->places[i].point))
        gps_mark(g->places[i].point.lat,g->places[i].point.lon,4,5);
    if(g->car.utc.year)gps_mark(g->car.lat,g->car.lon,5,6);
    if(g->fresh)gps_mark(g->live.latitude_e7,g->live.longitude_e7,6,6);
}
static esp_err_t gps_packet(eg_shell_t *s,eg_display_t *d,eg_display_region_t box,uint8_t *buf,size_t bytes)
{
    unsigned format=d->provider->info.format;
    unsigned bpp=format==EG_DISPLAY_RGB565?2:format==EG_DISPLAY_MONO1?1:3;
    unsigned width=box.width-s->x;
    if(width>bytes/bpp)width=bytes/bpp;
    if(!width)return ESP_ERR_NO_MEM;
    static const uint32_t palette[]={0x09131f,0x22425a,0x6788ae,0x57e2bf,0xffcf6e,0xff7d86,0xffffff};
    int y=s->y-box.height/2,x0=s->x-box.width/2;
    int radius=(box.height<box.width?box.height:box.width)/2-2;
    if(!s->x&&!s->y)gps_prepare(MAN(s)->view==GPS_SKY,radius);
    size_t n=format==EG_DISPLAY_MONO1?(width+7)/8:width*bpp;
    memset(buf,0,n);
    for(unsigned i=0;i<width;i++){
        int x=x0+(int)i;
        unsigned k=(x==0||y==0)?1:0;
        if(scene.sky){
            int r2=x*x+y*y;
            if(abs(r2-radius*radius)<radius*2 || abs(4*r2-radius*radius)<radius*3)k=2;
        }else if(!((x+eg_gps.pan_x)%48) || !((y+eg_gps.pan_y)%48))k=1;
        for(unsigned j=0;j<scene.count;j++){
            gps_marker_t p=scene.marks[j];
            int dx=x-p.x,dy=y-p.y;
            if(!p.radius && j){
                gps_marker_t a=scene.marks[j-1];
                if(y>=((a.y<p.y?a.y:p.y)-1) && y<=((a.y>p.y?a.y:p.y)+1) &&
                   x>=((a.x<p.x?a.x:p.x)-1) && x<=((a.x>p.x?a.x:p.x)+1)){
                    int64_t cross=(int64_t)dx*(a.y-p.y)-(int64_t)dy*(a.x-p.x);
                    int limit=2*(abs(a.y-p.y)+abs(a.x-p.x));
                    if(cross>=-limit && cross<=limit)k=p.color;
                }
            }else if(abs(dy)<=p.radius && abs(dx)<=p.radius && dx*dx+dy*dy<=p.radius*p.radius)k=p.color;
        }
        uint32_t c=palette[k];
#ifdef EG_GEO
        if(!scene.sky && (k<2 || (k==2 && !geo.overlay)))c=geo_pixel(x,y,c);
        if(format==EG_DISPLAY_MONO1){if(k>=2 || (c&0xff0000)>0x800000)buf[i/8]|=128>>(i%8);}
#else
        if(format==EG_DISPLAY_MONO1){if(k>=2)buf[i/8]|=128>>(i%8);}
        #endif
        else if(bpp==2){uint16_t v=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);memcpy(buf+2*i,&v,2);}
        else{buf[3*i]=c>>16;buf[3*i+1]=c>>8;buf[3*i+2]=c;}
    }
    eg_display_region_t part={box.x+s->x,box.y+s->y,width,1};
    esp_err_t e=eg_display_write(d,&part,buf,n);
    if(!e){s->x+=width;if(s->x==box.width){s->x=0;s->y++;}}
    return e;
}
