#include "eg_keyboard_render.h"
#include "eg_render_limits.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_keyboard_render_t)<=56,"keyboard render progress budget");
#endif
#define BIT(n) (UINT64_C(1)<<(n))
#define NONE UINT8_MAX
static uint16_t min16(uint16_t a,uint16_t b){return a<b?a:b;}

static esp_err_t prepare(const eg_keyboard_layout_request_t *q,eg_keyboard_layout_request_t *keys,eg_keyboard_rect_t *preview)
{
    if(!q||q->font_width<6||q->font_height<8||
        (uint32_t)q->viewport.x+q->viewport.width>UINT16_MAX||
        (uint32_t)q->viewport.y+q->viewport.height>UINT16_MAX)return ESP_ERR_INVALID_ARG;
    uint16_t minimum=(uint16_t)(q->font_height+2u);
    uint16_t h=min16((uint16_t)(q->viewport.height/8u),32);
    if(h<minimum)h=minimum;
    eg_keyboard_layout_t l;
    for(;;){
        if(q->viewport.height<=h)return ESP_ERR_NOT_SUPPORTED;
        *keys=*q;
        keys->viewport.y=(uint16_t)(q->viewport.y+h);
        keys->viewport.height=(uint16_t)(q->viewport.height-h);
        esp_err_t err=eg_keyboard_layout_select(keys,&l);
        if(!err)break;
        if(err!=ESP_ERR_NOT_SUPPORTED||h==minimum)return err;
        h=minimum;
    }
    *preview=(eg_keyboard_rect_t){.x=(uint16_t)(l.region.x+l.margin),.y=q->viewport.y,
        .width=(uint16_t)(l.region.width-2u*l.margin),.height=h};
    if(preview->width<12)return ESP_ERR_NOT_SUPPORTED;
    return ESP_OK;
}
bool eg_keyboard_render_fits(const eg_keyboard_layout_request_t *q)
{
    eg_keyboard_layout_request_t keys;eg_keyboard_rect_t preview;
    return prepare(q,&keys,&preview)==ESP_OK;
}
esp_err_t eg_keyboard_render_open(eg_keyboard_render_t *r,eg_keyboard_modal_t *m,
    eg_keyboard_t *k,eg_ui_input_t *router,const eg_keyboard_request_t *request,const eg_keyboard_layout_request_t *q)
{
    if(!r||!m)return ESP_ERR_INVALID_ARG;
    eg_keyboard_layout_request_t keys;eg_keyboard_rect_t preview;
    esp_err_t err=prepare(q,&keys,&preview);if(err)return err;
    err=eg_keyboard_modal_open(m,k,router,request,&keys);if(err)return err;
    *r=(eg_keyboard_render_t){.preview=preview,.region=NONE};
    m->present_methods=m->binding.methods;m->binding.methods=0;
    return ESP_OK;
}
esp_err_t eg_keyboard_render_relayout(eg_keyboard_render_t *r,eg_keyboard_modal_t *m,const eg_keyboard_layout_request_t *q)
{
    if(!r||!m||!m->present_methods)return ESP_ERR_INVALID_ARG;
    eg_keyboard_layout_request_t keys;eg_keyboard_rect_t preview;
    esp_err_t err=prepare(q,&keys,&preview);if(err)return err;
    err=eg_keyboard_modal_relayout(m,&keys);if(err)return err;
    r->preview=preview;r->valid=false;return ESP_OK;
}
static uint64_t key_bits(uint8_t count){return (BIT(count+2u)-1u)&~UINT64_C(3);}
static void mark(eg_keyboard_render_t *r,uint64_t bits)
{
    r->dirty|=bits;
    if(r->region!=NONE&&(bits&BIT(r->region)))r->x=r->y=0;
}
static uint8_t scale_for(uint16_t w,uint16_t h,uint8_t cells)
{
    uint16_t scale=min16((uint16_t)(w/(6u*cells)),(uint16_t)(h/8u));
    return (uint8_t)(scale>4?4:scale?scale:1);
}
static eg_display_region_t box(eg_keyboard_rect_t r)
{ return (eg_display_region_t){r.x,r.y,r.width,r.height}; }
static esp_err_t packet(eg_keyboard_render_t *r,const eg_keyboard_modal_t *m,eg_display_t *d,
    const eg_keyboard_view_t *v,void *scratch,size_t bytes)
{
    const uint8_t format=d->provider->info.format;
    uint32_t fg=format==EG_DISPLAY_MONO1?1:format==EG_DISPLAY_RGB565?0xffff:0xffffff;
    uint32_t bg=format==EG_DISPLAY_MONO1?0:format==EG_DISPLAY_RGB565?0x0841:0x080810;
    eg_display_region_t p=box(r->layout.region);
    char label[6];const char *text=NULL;
    uint8_t flags=0,scale=1;uint16_t caret=0,count=0;
    if(!r->region){
        if(r->full_clear)p=(eg_display_region_t){0,0,d->provider->info.width,d->provider->info.height};
    }else if(r->region==1){
        p=box(r->preview);
        scale=scale_for(p.width,p.height,3); /* leave room for text, cursor and error */
        uint16_t cells=(uint16_t)(p.width/(6u*scale));
        flags=EG_RENDER_KEYBOARD_LEFT|EG_RENDER_KEYBOARD_CARET;
        if(m->last_error){
            flags|=EG_RENDER_KEYBOARD_ERROR;
            bg=format==EG_DISPLAY_MONO1?1:format==EG_DISPLAY_RGB565?0x7800:0x600c0c;
            if(format==EG_DISPLAY_MONO1)fg=0;
        }
        uint16_t room=(uint16_t)(cells-1u-!!m->last_error);
        uint16_t start=v->cursor>room?(uint16_t)(v->cursor-room):0;
        count=min16((uint16_t)(v->length-start),room);caret=(uint16_t)(v->cursor-start);
        if(v->sensitive)flags|=EG_RENDER_KEYBOARD_MASK;
        else text=v->text+start; /* sensitive bytes are never passed to raster */
    }else{
        uint8_t index=(uint8_t)(r->region-2u);eg_keyboard_key_t key;
        if(!eg_keyboard_mode_page_at(&r->layout,(eg_keyboard_mode_t)r->mode,r->page,index,&key))return ESP_ERR_INVALID_STATE;
        p=box(key.rect);
        bool selected=index==r->focus;
        if(format==EG_DISPLAY_MONO1){fg=selected?1:0;bg=selected?0:1;}
        else {if(selected)fg=0;bg=format==EG_DISPLAY_RGB565?(selected?0x7e9f:0x2104):(selected?0x78d0ff:0x202028);}
        count=eg_keyboard_key_label(&key,r->uppercase,label);
        if(key.action==EG_KEYBOARD_KEY_BACKSPACE){label[0]=EG_RENDER_KEYBOARD_BACKSPACE;count=1;}
        if(!count)return ESP_ERR_INVALID_STATE;
        scale=scale_for((uint16_t)(p.width-2u*r->layout.padding),(uint16_t)(p.height-2u*r->layout.padding),(uint8_t)count);
        text=label;
    }
    esp_err_t err=eg_render_keyboard_packet(d,&p,text,count,scale,fg,bg,flags,caret,scratch,bytes,&r->x,&r->y);
    if(!err&&r->y==p.height){
        r->dirty&=~BIT(r->region);r->region=NONE;r->x=r->y=0;
    }
    return err;
}
static esp_err_t fail(eg_keyboard_render_t *r,eg_keyboard_modal_t *m,eg_ui_render_t *parent,esp_err_t err)
{
    esp_err_t close=eg_keyboard_modal_close(m);
    eg_ui_render_invalidate(parent);r->valid=false;r->dirty=0;r->region=NONE;
    return err?err:close;
}
esp_err_t eg_keyboard_render_step(eg_keyboard_render_t *r,eg_keyboard_modal_t *m,eg_ui_render_t *parent,
    uint8_t parent_focus,uint8_t budget,void *scratch,size_t capacity,bool *pending)
{
    if(!pending)return ESP_ERR_INVALID_ARG;
    *pending=false;
    if(!r||!parent||!parent->ui||!parent->display||!scratch||capacity<EG_RENDER_MIN_BYTES||!budget)return ESP_ERR_INVALID_ARG;
    if(!m||m->result!=EG_KEYBOARD_MODAL_ACTIVE){
        if(r->token||r->valid){eg_ui_render_invalidate(parent);*r=(eg_keyboard_render_t){0};}
        return eg_ui_render_step(parent,parent_focus,budget,scratch,capacity,pending);
    }
    eg_ui_status_t s;eg_keyboard_view_t v;
    if(!m->present_methods||!m->router||m->router->ui!=parent->ui||m->router->modal!=&m->binding||
        eg_ui_status(parent->ui,&s)||!s.display_active||s.revision!=m->router->revision||
        eg_keyboard_view(m->keyboard,m->token,&v)||
        !m->count||m->count>61||r->preview.width<12||r->preview.height<8||
        (uint32_t)r->preview.x+r->preview.width>s.grid.width||
        (uint32_t)r->preview.y+r->preview.height>m->layout.region.y)return fail(r,m,parent,ESP_ERR_INVALID_STATE);
    eg_ui_render_invalidate(parent);
    uint8_t focus=m->binding.methods?eg_keyboard_modal_focus(m):
        (m->present_methods&EG_KEYBOARD_PHYSICAL)?0:NONE;
    if(!r->valid||r->token!=m->token||memcmp(&r->layout,&m->layout,sizeof(r->layout))){
        r->full_clear=true;r->dirty=key_bits(m->count)|3u;r->region=NONE;r->x=r->y=0;
        r->layout=m->layout;
    }else if(r->mode!=m->mode||r->page!=m->page){
        /* Retain an unfinished full-screen clear; otherwise only erase
         * the keypad area, since its previous page has different keys. */
        r->full_clear=r->full_clear&&(r->dirty&1u);
        r->dirty=key_bits(m->count)|3u;r->region=NONE;r->x=r->y=0;
    }else{
        if(r->revision!=m->revision)mark(r,BIT(1));
        if(r->uppercase!=m->uppercase)mark(r,key_bits(m->count));
        if(r->focus!=focus){
            if(r->focus<m->count)mark(r,BIT(r->focus+2u));
            if(focus<m->count)mark(r,BIT(focus+2u));
        }
    }
    r->valid=true;r->token=m->token;r->revision=m->revision;
    r->mode=m->mode;r->page=m->page;r->uppercase=m->uppercase;r->focus=focus;
    size_t bytes=eg_render_limits(&budget);
    if(bytes>capacity)bytes=capacity;
    while(budget--&&r->dirty){
        if(r->region==NONE){r->region=0;while(!(r->dirty&BIT(r->region)))++r->region;}
        esp_err_t err=packet(r,m,parent->display,&v,scratch,bytes);
        if(err)return fail(r,m,parent,err);
    }
    if(!r->dirty&&!m->binding.methods){
        /* Refresh drops edges/queued input collected during paint. Focus
         * starts at the already-painted first key (or NONE for touch). */
        m->binding.methods=m->present_methods;
        esp_err_t err=eg_ui_input_modal_refresh(m->router,&m->binding);
        if(err)return fail(r,m,parent,err);
    }
    *pending=r->dirty!=0;return ESP_OK;
}
