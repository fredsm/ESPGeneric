#include "eg_render.h"
#include <string.h>

static esp_err_t check(eg_display_t *m, const eg_display_region_t *r, uint8_t *format)
{
    eg_display_status_t s;
    if (eg_display_status(m,&s) || s.state!=EG_DISPLAY_ACTIVE || s.busy ||
        (m->events && m->events->dispatching)) return ESP_ERR_INVALID_STATE;
    if (!r || !r->width || !r->height || r->x>=s.info.width || r->y>=s.info.height ||
        r->width>s.info.width-r->x || r->height>s.info.height-r->y)
        return ESP_ERR_INVALID_ARG;
    *format=s.info.format;
    return ESP_OK;
}
static size_t row_bytes(uint8_t f, size_t w)
{
    return f==EG_DISPLAY_MONO1 ? (w+7)/8 : w*(f==EG_DISPLAY_RGB565?2:3);
}
static bool valid_color(uint8_t f, uint32_t c)
{
    return c <= (f==EG_DISPLAY_MONO1?1u:f==EG_DISPLAY_RGB565?0xffffu:0xffffffu);
}
static void pixel(uint8_t f, uint8_t *p, size_t x, uint32_t c)
{
    if (f==EG_DISPLAY_MONO1) {
        uint8_t mask=(uint8_t)(0x80u>>(x&7));
        if(c) p[x/8]|=mask; else p[x/8]&=(uint8_t)~mask;
    } else if(f==EG_DISPLAY_RGB565) {
        p[x*2]=(uint8_t)c; p[x*2+1]=(uint8_t)(c>>8);
    } else {
        p[x*3]=(uint8_t)(c>>16); p[x*3+1]=(uint8_t)(c>>8); p[x*3+2]=(uint8_t)c;
    }
}
esp_err_t eg_render_rows(eg_display_t *m, const eg_display_region_t *r,
                         const void *pixels, size_t bytes, size_t stride)
{
    uint8_t f; esp_err_t e=check(m,r,&f);
    if(e) return e;
    if(!pixels) return ESP_ERR_INVALID_ARG;
    size_t row=row_bytes(f,r->width), other=r->height-1u;
    if(stride<row || (other && stride>(SIZE_MAX-row)/other) || bytes!=other*stride+row)
        return ESP_ERR_INVALID_SIZE;
    if(stride==row) return eg_display_write(m,r,pixels,bytes);
    for(uint32_t y=0;y<r->height;y++) {
        eg_display_region_t t={r->x,(uint16_t)(r->y+y),r->width,1};
        e=eg_display_write(m,&t,(const uint8_t *)pixels+y*stride,row);
        if(e) return e;
    }
    return ESP_OK;
}
esp_err_t eg_render_fill(eg_display_t *m, const eg_display_region_t *r,
                         uint32_t color, void *scratch, size_t capacity)
{
    uint8_t f; esp_err_t e=check(m,r,&f);
    if(e) return e;
    if(!scratch || !valid_color(f,color)) return ESP_ERR_INVALID_ARG;
    if(capacity<row_bytes(f,1)) return ESP_ERR_INVALID_SIZE;
    /* Limit arithmetic and work to logical geometry; use multi-row strips
     * when a full row fits, otherwise split horizontally one row at a time. */
    size_t row=row_bytes(f,r->width), tw=r->width, th=1;
    if(capacity>=row) {
        th=capacity/row; if(th>r->height) th=r->height;
    } else {
        tw=f==EG_DISPLAY_MONO1?capacity*8:capacity/(f==EG_DISPLAY_RGB565?2:3);
    }
    size_t tile_row=row_bytes(f,tw);
    uint8_t *p=scratch;
    memset(p,0,tile_row);
    for(size_t x=0;x<tw;x++) pixel(f,p,x,color);
    for(size_t y=1;y<th;y++) memcpy(p+y*tile_row,p,tile_row);
    for(uint32_t y=0;y<r->height;y+=(uint32_t)th) {
        for(uint32_t x=0;x<r->width;x+=(uint32_t)tw) {
            uint16_t w=(uint16_t)((r->width-x<tw)?r->width-x:tw);
            uint16_t h=(uint16_t)((r->height-y<th)?r->height-y:th);
            eg_display_region_t t={(uint16_t)(r->x+x),(uint16_t)(r->y+y),w,h};
            e=eg_display_write(m,&t,p,row_bytes(f,w)*h);
            if(e) return e;
        }
    }
    return ESP_OK;
}
esp_err_t eg_render_outline(eg_display_t *m, const eg_display_region_t *r,
                            uint32_t color, void *scratch, size_t capacity)
{
    uint8_t f; esp_err_t e=check(m,r,&f);
    if(e) return e;
    if(r->width<=2 || r->height<=2) return eg_render_fill(m,r,color,scratch,capacity);
    eg_display_region_t t={r->x,r->y,r->width,1};
    e=eg_render_fill(m,&t,color,scratch,capacity); if(e) return e;
    t.y=(uint16_t)(r->y+r->height-1); e=eg_render_fill(m,&t,color,scratch,capacity); if(e) return e;
    t=(eg_display_region_t){r->x,(uint16_t)(r->y+1),1,(uint16_t)(r->height-2)};
    e=eg_render_fill(m,&t,color,scratch,capacity); if(e) return e;
    t.x=(uint16_t)(r->x+r->width-1);
    return eg_render_fill(m,&t,color,scratch,capacity);
}
/* Five column, seven row basic bitmap glyphs; bit 0 is the top row. */
static const uint8_t glyphs[][5]={
 {0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x62,0x51,0x49,0x49,0x46},
 {0x22,0x41,0x49,0x49,0x36},{0x18,0x14,0x12,0x7f,0x10},{0x2f,0x49,0x49,0x49,0x31},
 {0x3e,0x49,0x49,0x49,0x32},{1,0x71,9,5,3},{0x36,0x49,0x49,0x49,0x36},{0x26,0x49,0x49,0x49,0x3e},
 {0x7e,9,9,9,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},
 {0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,9,9,9,1},
 {0x3e,0x41,0x49,0x49,0x7a},{0x7f,8,8,8,0x7f},{0,0x41,0x7f,0x41,0},
 {0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
 {0x7f,2,0x0c,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},
 {0x7f,9,9,9,6},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,9,0x19,0x29,0x46},
 {0x26,0x49,0x49,0x49,0x32},{1,1,0x7f,1,1},{0x3f,0x40,0x40,0x40,0x3f},
 {0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x30,0x40,0x3f},{0x63,0x14,8,0x14,0x63},
 {7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},
 {0,0,0,0,0},{0,0,0x60,0x60,0},{8,8,8,8,8},{0,0x36,0x36,0,0},{2,1,0x59,9,6},
 {0,0,0x5f,0,0},{0x20,0x10,8,4,2}
};
static const uint8_t *glyph(unsigned char c)
{
    if(c>='a' && c<='z') c=(unsigned char)(c-'a'+'A');
    if(c>='0' && c<='9') return glyphs[c-'0'];
    if(c>='A' && c<='Z') return glyphs[10+c-'A'];
    switch(c){case ' ':return glyphs[36];case '.':return glyphs[37];case '-':return glyphs[38];
    case ':':return glyphs[39];case '!':return glyphs[41];case '/':return glyphs[42];default:return glyphs[40];}
}
#ifdef EG_RENDER_KEYBOARD
/* Exact 5x7 lowercase and punctuation. Ordinary UI remains uppercase
 * even with the keyboard compiled. These tables are flash-only. */
static const uint8_t lower[][5]={
 {0x20,0x54,0x54,0x54,0x78},{0x7f,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},
 {0x38,0x44,0x44,0x48,0x7f},{0x38,0x54,0x54,0x54,0x18},{8,0x7e,9,1,2},
 {0x0c,0x52,0x52,0x52,0x3e},{0x7f,8,4,4,0x78},{0,0x44,0x7d,0x40,0},
 {0x20,0x40,0x44,0x3d,0},{0x7f,0x10,0x28,0x44,0},{0,0x41,0x7f,0x40,0},
 {0x7c,4,0x18,4,0x78},{0x7c,8,4,4,0x78},{0x38,0x44,0x44,0x44,0x38},
 {0x7c,0x14,0x14,0x14,8},{8,0x14,0x14,0x18,0x7c},{0x7c,8,4,4,8},
 {0x48,0x54,0x54,0x54,0x20},{4,0x3f,0x44,0x40,0x20},{0x3c,0x40,0x40,0x20,0x7c},
 {0x1c,0x20,0x40,0x20,0x1c},{0x3c,0x40,0x30,0x40,0x3c},{0x44,0x28,0x10,0x28,0x44},
 {0x0c,0x50,0x50,0x50,0x3c},{0x44,0x64,0x54,0x4c,0x44}
};
static const uint8_t punctuation[][5]={
 /* ! through / */
 {0,0,0x5f,0,0},{0,7,0,7,0},{0x14,0x7f,0x14,0x7f,0x14},{0x24,0x2a,0x7f,0x2a,0x12},
 {0x23,0x13,8,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,0,3,0,0},
 {0,0x1c,0x22,0x41,0},{0,0x41,0x22,0x1c,0},{0x14,8,0x3e,8,0x14},
 {8,8,0x3e,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
 /* : through @ */
 {0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{8,0x14,0x22,0x41,0},{0x14,0x14,0x14,0x14,0x14},
 {0,0x41,0x22,0x14,8},{2,1,0x59,9,6},{0x3e,0x41,0x5d,0x55,0x1e},
 /* [ through ` */
 {0,0x7f,0x41,0x41,0},{2,4,8,0x10,0x20},{0,0x41,0x41,0x7f,0},{4,2,1,2,4},
 {0x40,0x40,0x40,0x40,0x40},{0,1,2,4,0},
 /* { through ~ */
 {8,0x36,0x41,0x41,0},{0,0,0x7f,0,0},{0,0x41,0x41,0x36,8},{8,4,8,0x10,8}
};
/* Left-pointing Backspace outline with a cross, not a trash icon. */
static const uint8_t backspace[5]={8,0x14,0x3e,0x2a,0x3e};
static const uint8_t *exact_glyph(unsigned char c)
{
    if(c>='a'&&c<='z')return lower[c-'a'];
    if(c>='!'&&c<='/')return punctuation[c-'!'];
    if(c>=':'&&c<='@')return punctuation[15+c-':'];
    if(c>='['&&c<='`')return punctuation[22+c-'['];
    if(c>='{'&&c<='~')return punctuation[28+c-'{'];
    if(c==EG_RENDER_KEYBOARD_BACKSPACE)return backspace;
    return glyph(c);
}
#endif
esp_err_t eg_render_text(eg_display_t *m, uint16_t x, uint16_t y,
                        const char *text, size_t count, uint32_t fg, uint32_t bg,
                        void *scratch, size_t capacity)
{
    if(!text || !scratch || !count || count>UINT16_MAX/6u) return ESP_ERR_INVALID_ARG;
    eg_display_region_t t={x,y,(uint16_t)(count*6),8};
    uint8_t f; esp_err_t e=check(m,&t,&f); if(e) return e;
    if(!valid_color(f,fg)||!valid_color(f,bg)) return ESP_ERR_INVALID_ARG;
    size_t row=row_bytes(f,6); if(capacity<row*8) return ESP_ERR_INVALID_SIZE;
    t.width=6; uint8_t *p=scratch;
    for(size_t i=0;i<count;i++){
        const uint8_t *g=glyph((unsigned char)text[i]);
        memset(p,0,row*8);
        for(size_t j=0;j<8;j++) for(size_t k=0;k<6;k++)
            pixel(f,p+j*row,k,(k<5 && j<7 && (g[k]&(1u<<j)))?fg:bg);
        t.x=(uint16_t)(x+i*6);
        e=eg_display_write(m,&t,p,row*8); if(e) return e;
    }
    return ESP_OK;
}

#ifdef EG_RENDER_KEYBOARD
enum { EXACT=16u };
static esp_err_t label_packet(eg_display_t *m,const eg_display_region_t *r,
    const char *text,size_t count,uint8_t scale,uint32_t fg,uint32_t bg,
    void *scratch,size_t capacity,uint16_t *x,uint16_t *y,uint8_t flags,uint16_t caret)
#else
esp_err_t eg_render_label_packet(eg_display_t *m,const eg_display_region_t *r,
    const char *text,size_t count,uint8_t scale,uint32_t fg,uint32_t bg,
    void *scratch,size_t capacity,uint16_t *x,uint16_t *y)
#endif
{
    uint8_t f;esp_err_t e=check(m,r,&f);if(e)return e;
#ifdef EG_RENDER_KEYBOARD
    if((flags&EG_RENDER_KEYBOARD_CARET)&&caret>count)return ESP_ERR_INVALID_ARG;
    if(count&&!text&&!(flags&EG_RENDER_KEYBOARD_MASK))return ESP_ERR_INVALID_ARG;
#else
    if(count&&!text)return ESP_ERR_INVALID_ARG;
#endif
    if(!scratch || !x || !y || x==y || !scale || scale>4 ||
       !valid_color(f,fg) || !valid_color(f,bg) || *x>=r->width || *y>=r->height)
        return ESP_ERR_INVALID_ARG;
    if(capacity<row_bytes(f,1))return ESP_ERR_INVALID_SIZE;
    size_t w=r->width,h=1,row=row_bytes(f,w);
    if(row<=capacity && !*x) {
        h=capacity/row;
        if(h>(size_t)(r->height-*y))h=r->height-*y;
    } else {
        /* Bound capacity arithmetic even for unusually large caller buffers. */
        if(capacity>row)capacity=row;
        w=f==EG_DISPLAY_MONO1?capacity*8:capacity/(f==EG_DISPLAY_RGB565?2:3);
        if(w>(size_t)(r->width-*x))w=r->width-*x;
        row=row_bytes(f,w);
    }
    size_t cw=6u*scale,ch=8u*scale;
#ifdef EG_RENDER_KEYBOARD
    /* The exact path adds at most two display-only cells. Clamp before
     * addition so even invalid very long caller lengths cannot overflow. */
    size_t cells=count>r->width/cw?r->width/cw:count;
    if(flags&EG_RENDER_KEYBOARD_CARET)++cells;
    if(flags&EG_RENDER_KEYBOARD_ERROR)++cells;
    if(cells>r->width/cw)cells=r->width/cw;
    if(r->height<ch)cells=0;
    size_t left=flags&EG_RENDER_KEYBOARD_LEFT?0:(r->width-cells*cw)/2,top=cells?(r->height-ch)/2:0;
#else
    if(count>r->width/cw)count=r->width/cw;
    if(r->height<ch)count=0;
    size_t cells=count,left=(r->width-count*cw)/2,top=count?(r->height-ch)/2:0;
#endif
    uint8_t *p=scratch;
    memset(p,0,row*h);
    for(size_t j=0;j<h;j++){
        size_t py=*y+j;
        for(size_t i=0;i<w;i++){
            size_t px=*x+i;
            bool ink=false;
            if(cells && py>=top && py<top+7u*scale && px>=left && px<left+cells*cw){
                size_t dx=px-left,col=(dx%cw)/scale;
                if(col<5){
                    size_t at=dx/cw;
#ifdef EG_RENDER_KEYBOARD
                    unsigned char c;
                    if((flags&EG_RENDER_KEYBOARD_ERROR)&&!at)c='!';
                    else{
                        if(flags&EG_RENDER_KEYBOARD_ERROR)--at;
                        if((flags&EG_RENDER_KEYBOARD_CARET)&&at==caret)c='|';
                        else{
                            if((flags&EG_RENDER_KEYBOARD_CARET)&&at>caret)--at;
                            c=(flags&EG_RENDER_KEYBOARD_MASK)?'*':(unsigned char)text[at];
                        }
                    }
                    const uint8_t *g=flags&EXACT?exact_glyph(c):glyph(c);
#else
                    const uint8_t *g=glyph((unsigned char)text[at]);
#endif
                    ink=(g[col]&(1u<<((py-top)/scale)))!=0;
                }
            }
            pixel(f,p+j*row,i,ink?fg:bg);
        }
    }
    eg_display_region_t packet={(uint16_t)(r->x+*x),(uint16_t)(r->y+*y),(uint16_t)w,(uint16_t)h};
    e=eg_display_write(m,&packet,p,row*h);
    if(!e){
        if(*x+w==r->width){*x=0;*y=(uint16_t)(*y+h);}
        else *x=(uint16_t)(*x+w);
    }
    return e;
}
#ifdef EG_RENDER_KEYBOARD
esp_err_t eg_render_label_packet(eg_display_t *m,const eg_display_region_t *r,const char *text,size_t count,
    uint8_t scale,uint32_t fg,uint32_t bg,void *scratch,size_t capacity,uint16_t *x,uint16_t *y)
{ return label_packet(m,r,text,count,scale,fg,bg,scratch,capacity,x,y,0,0); }
esp_err_t eg_render_keyboard_packet(eg_display_t *m,const eg_display_region_t *r,const char *text,size_t count,
    uint8_t scale,uint32_t fg,uint32_t bg,uint8_t flags,uint16_t caret,void *scratch,size_t capacity,uint16_t *x,uint16_t *y)
{
    if(flags&~(EG_RENDER_KEYBOARD_LEFT|EG_RENDER_KEYBOARD_MASK|EG_RENDER_KEYBOARD_CARET|EG_RENDER_KEYBOARD_ERROR))
        return ESP_ERR_INVALID_ARG;
    return label_packet(m,r,text,count,scale,fg,bg,scratch,capacity,x,y,(uint8_t)(flags|EXACT),caret);
}
#endif
