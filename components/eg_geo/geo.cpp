// ESPGeneric adapter for Callisto's portable PMTiles v3 and MVT readers.
// The shell serializes all decoder jobs. Bound every transient allocation.
#include "eg_geo.h"
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <new>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
#include "callisto/pmtiles_reader.h"
#include "callisto/map_vector_tile.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "callisto/gps_dbd_protocol.h"
namespace {
struct alignas(max_align_t) Block {size_t size;geo_cache_t *owner;};
geo_cache_t *active;
void *reserve(size_t n){
    if(!active || !n || active->used>=active->limit || n>active->limit-active->used ||
       sizeof(Block)>active->limit-active->used-n){
        if(active)active->denied++;
        return nullptr;
    }
    size_t bytes=n+sizeof(Block);
#ifdef ESP_PLATFORM
    void *raw=heap_caps_malloc(bytes,MALLOC_CAP_8BIT);
#else
    void *raw=std::malloc(bytes);
#endif
    if(!raw){active->denied++;return nullptr;}
    auto b=new(raw) Block{bytes,active};
    active->used+=bytes;
    if(active->used>active->peak)active->peak=active->used;
    return b+1;
}
void release(void *p){
    if(!p)return;
    Block *b=static_cast<Block*>(p)-1;
    b->owner->used-=b->size;
    std::free(b);
}
void *resize(void *p,size_t n){
    if(!p)return reserve(n);
    if(!n){release(p);return nullptr;}
    size_t old=(static_cast<Block*>(p)-1)->size-sizeof(Block);
    if(n<=old)return p;
    void *q=reserve(n);
    if(q){std::memcpy(q,p,old);release(p);}
    return q;
}
}
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 256
#define STBI_MALLOC reserve
#define STBI_REALLOC resize
#define STBI_FREE release
#define STB_IMAGE_IMPLEMENTATION
#include "callisto/third_party/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
namespace {
using namespace maps;
struct Buffer {
    void *data;
    explicit Buffer(size_t n):data(reserve(n)){}
    ~Buffer(){release(data);}
    uint8_t *bytes(){return static_cast<uint8_t*>(data);}
};
bool locate(geo_read_t read,void *ctx,uint64_t size,geo_tile_t &t,pmtiles::Range &range){
    using namespace pmtiles;
    uint8_t raw[header_bytes];
    Header h;
    uint64_t id;
    if(size<header_bytes || !read(ctx,0,raw,sizeof raw) || !parse_header(raw,sizeof raw,size,h) ||
       h.internal_compression!=1 || h.tile_compression!=1 || (h.tile_type!=1 && h.tile_type!=2) ||
       t.z<h.min_zoom || t.z>h.max_zoom || !tile_id(t.z,t.x,t.y,id))return false;
    t.type=h.tile_type;t.min_zoom=h.min_zoom;t.max_zoom=h.max_zoom;
    Range dir=h.root;
    for(unsigned depth=0;depth<4;depth++){
        if(!dir.length || dir.length>32768)return false;
        Buffer data(dir.length);
        size_t count=0;
        if(!data.data || !read(ctx,dir.offset,data.data,dir.length) ||
           !directory_count(data.bytes(),dir.length,count) || !count || count>1024)return false;
        Buffer mem(count*sizeof(Entry));
        if(!mem.data)return false;
        auto entries=static_cast<Entry*>(mem.data);
        for(size_t i=0;i<count;i++)new(&entries[i]) Entry{};
        if(!decode_directory(data.bytes(),dir.length,entries,count,count))return false;
        auto e=find_entry(entries,count,id);
        if(!e)return false;
        if(e->run)return within(h.tiles,e->offset,e->length,range);
        if(!within(h.leaves,e->offset,e->length,dir))return false;
    }
    return false;
}
struct Brush {
    geo_tile_t *tile;
    int x=0,y=0,first_x=0,first_y=0;
    unsigned extent=0,commands=0;
    bool failed=false;
};
bool draw(mvt::Command cmd,int32_t x,int32_t y,void *ptr){
    auto &b=*static_cast<Brush*>(ptr);
    int n=(int)b.tile->side;
    if(++b.commands>8192 || !b.extent){b.failed=true;return false;}
    int tx=int(fmax(-n,fmin(2*n,double(x)*n/b.extent)));
    int ty=int(fmax(-n,fmin(2*n,double(y)*n/b.extent)));
    if(cmd==mvt::Command::Close){tx=b.first_x;ty=b.first_y;}
    if(cmd==mvt::Command::Move){b.x=b.first_x=tx;b.y=b.first_y=ty;}
    int dx=abs(tx-b.x),dy=-abs(ty-b.y),err=dx+dy;
    for(;;){
        if(b.x>=0 && b.y>=0 && b.x<n && b.y<n)b.tile->pixels[b.y*n+b.x]=0xf5;
        if(tx==b.x && ty==b.y)break;
        int e=2*err;
        if(e>=dy){err+=dy;b.x+=b.x<tx?1:-1;}
        if(e<=dx){err+=dx;b.y+=b.y<ty?1:-1;}
    }
    return true;
}
bool feature(const mvt::Layer &layer,const mvt::Feature &f,void *ctx){
    auto &b=*static_cast<Brush*>(ctx);
    b.extent=layer.extent;
    if(!mvt::draw_validated(f,draw,ctx))b.failed=true;
    return !b.failed;
}
bool decode(geo_tile_t &t,geo_read_t read,void *ctx,pmtiles::Range range){
    if(!range.length || range.length>131072)return false;
    Buffer data(range.length);
    if(!data.data || !read(ctx,range.offset,data.data,range.length))return false;
    t.side=active->limit>=262144?256:64;
    t.pixels=static_cast<uint8_t*>(reserve(t.side*t.side));
    if(!t.pixels)return false;
    if(t.type==1){
        memset(t.pixels,0x26,t.side*t.side);
        Brush b{&t};
        return mvt::visit({data.bytes(),size_t(range.length)},feature,&b) && b.commands && !b.failed;
    }
    int w=0,h=0,ch=0;
    auto rgb=stbi_load_from_memory(data.bytes(),int(range.length),&w,&h,&ch,3);
    if(!rgb || w!=h || w<=0){release(rgb);return false;}
    for(unsigned y=0;y<t.side;y++)for(unsigned x=0;x<t.side;x++){
        const uint8_t *p=rgb+3*((y*h/t.side)*w+x*w/t.side);
        t.pixels[y*t.side+x]=(p[0]&224)|((p[1]>>3)&28)|(p[2]>>6);
    }
    release(rgb);return true;
}
}
void eg_geo_clear(geo_cache_t *cache){
    release(cache->tile.pixels);cache->tile={};
}
bool eg_geo_load(geo_cache_t *c,geo_read_t read,void *ctx,uint64_t size,bool archive,unsigned z,unsigned x,unsigned y){
    if(active || !c || !read || z>22 || x>=(1u<<z) || y>=(1u<<z))return false;
    active=c;
    geo_tile_t tile{nullptr,0,x,y,z,z,z,2};
    maps::pmtiles::Range range{0,size};
    bool ok=(!archive || locate(read,ctx,size,tile,range)) && decode(tile,read,ctx,range);
    if(ok){eg_geo_clear(c);c->tile=tile;c->loads++;}
    else{release(tile.pixels);c->errors++;}
    active=nullptr;
    return ok;
}
bool eg_geo_prediction(const uint8_t *p,size_t n,unsigned y,unsigned m,unsigned d){
    if(y<2020 || y>2099 || !gps_aga::date_ok(y-2000,m,d))return false;
    tm day{};day.tm_year=y-1900;day.tm_mon=m-1;day.tm_mday=d;
    return gps_aga::validate(p,n,&day);
}
bool eg_geo_database(const uint8_t *p,size_t n,uint32_t identity,uint32_t saved,uint32_t now,uint32_t receiver){
    if(!identity || !p || !n || n>gps_dbd::capacity)return false;
    gps_dbd::Header header{};
    header.utc=saved;header.identity.verified=3;header.identity.firmware=identity;
    auto current=header.identity;current.firmware=receiver;
    if(!gps_dbd::eligible(header,current,now,1))return false;
    while(n){
        unsigned k=gps_dbd::length(p,n);
        if(!k)return false;
        p+=k;n-=k;
    }
    return true;
}

bool eg_geo_ack(const uint8_t *frame,size_t size,const uint8_t *reply,size_t count){
    gps_aiding::AckDecoder decoder;
    gps_aiding::Signature signature;
    gps_aiding::Ack ack;
    if(!frame || !reply || size>2048 || count>2048 || !gps_aiding::signature(frame,size,signature))return false;
    for(size_t i=0;i<count;i++)if(decoder.feed(reply[i],i,ack) && ack.message==signature)
        return ack.result==gps_aiding::Result::Accepted;
    return false;
}
