#include "eg_keyboard_layout.h"
#include <stddef.h>

_Static_assert(sizeof(eg_keyboard_layout_t)<=16,"keyboard geometry state budget");
_Static_assert(sizeof(eg_keyboard_key_t)<=14,"keyboard key result budget");

/* Semantic definitions stay in flash. label_cells covers the fallback
 * labels (Aa, 123, #+=, BS, DEL, <, >, Space, ENT, CLR, X). The renderer
 * may substitute the agreed symbols later; no font changes are made here. */
typedef struct { uint8_t action,weight,cells; char character; } key_def_t;
typedef struct { const key_def_t *keys; uint8_t count; } row_def_t;
_Static_assert(sizeof(key_def_t)==4,"immutable key definition budget");
#define CH(c) {EG_KEYBOARD_KEY_CHARACTER,2,1,c}
#define KEY(a,w,n) {EG_KEYBOARD_KEY_##a,w,n,0}
#define SPACE {EG_KEYBOARD_KEY_SPACE,10,5,' '}
#define ROW(a) {a,(uint8_t)(sizeof(a)/sizeof((a)[0]))}
static const key_def_t digits[]={CH('1'),CH('2'),CH('3'),CH('4'),CH('5'),CH('6'),CH('7'),CH('8'),CH('9'),CH('0'),KEY(BACKSPACE,3,2)};
static const key_def_t qwerty[]={CH('q'),CH('w'),CH('e'),CH('r'),CH('t'),CH('y'),CH('u'),CH('i'),CH('o'),CH('p')};
static const key_def_t asdf[]={CH('a'),CH('s'),CH('d'),CH('f'),CH('g'),CH('h'),CH('j'),CH('k'),CH('l'),KEY(DELETE,3,3)};
static const key_def_t full_lower[]={KEY(CASE,3,2),CH('z'),CH('x'),CH('c'),CH('v'),CH('b'),CH('n'),CH('m'),KEY(ENTER,4,3)};
static const key_def_t standard_lower[]={KEY(CASE,3,2),CH('z'),CH('x'),CH('c'),CH('v'),CH('b'),CH('n'),CH('m'),KEY(BACKSPACE,3,2)};
static const key_def_t footer[]={KEY(NUMERIC,3,3),KEY(SYMBOLS,3,3),KEY(LEFT,2,1),SPACE,KEY(RIGHT,2,1),KEY(CLEAR,3,3),KEY(CANCEL,2,1)};
static const key_def_t standard_footer[]={KEY(NUMERIC,3,3),KEY(SYMBOLS,3,3),KEY(LEFT,2,1),SPACE,KEY(RIGHT,2,1),KEY(CLEAR,3,3),KEY(CANCEL,2,1),KEY(ENTER,4,3)};
static const row_def_t full[]={ROW(digits),ROW(qwerty),ROW(asdf),ROW(full_lower),ROW(footer)};
static const row_def_t standard[]={ROW(qwerty),ROW(asdf),ROW(standard_lower),ROW(standard_footer)};
#undef CH
#undef KEY
#undef SPACE
#undef ROW

static const row_def_t *rows(uint8_t kind,uint8_t *count)
{
    switch(kind){
    case EG_KEYBOARD_LAYOUT_FULL_QWERTY:*count=(uint8_t)(sizeof(full)/sizeof(full[0]));return full;
    case EG_KEYBOARD_LAYOUT_STANDARD_QWERTY:*count=(uint8_t)(sizeof(standard)/sizeof(standard[0]));return standard;
    default:*count=0;return NULL;
    }
}
static uint32_t max32(uint32_t a,uint32_t b){return a>b?a:b;}
static bool rect_valid(const eg_keyboard_rect_t *r)
{
    return r->width && r->height && (uint32_t)r->x+r->width<=UINT16_MAX &&
        (uint32_t)r->y+r->height<=UINT16_MAX;
}
static uint32_t key_min(const eg_keyboard_layout_t *l,const key_def_t *k)
{ return max32(l->min_key_width,(uint32_t)l->font_width*k->cells+2u*l->padding); }
static uint32_t row_min(const eg_keyboard_layout_t *l,const row_def_t *r,uint32_t *weight)
{
    uint32_t width=0;*weight=0;
    for(uint8_t i=0;i<r->count;i++){
        width+=key_min(l,&r->keys[i]);*weight+=r->keys[i].weight;
    }
    return width;
}
static bool fits(const eg_keyboard_layout_t *l,const row_def_t *r,uint8_t count)
{
    if(!l || !r || !count || !rect_valid(&l->region) || !l->font_width || !l->font_height ||
       !l->min_key_width || !l->min_key_height)return false;
    uint32_t vertical=max32(l->min_key_height,(uint32_t)l->font_height+2u*l->padding)*count;
    if(vertical+2u*l->margin+(count-1u)*l->gap>l->region.height)return false;
    for(uint8_t i=0;i<count;i++){
        uint32_t weight;
        if(row_min(l,&r[i],&weight)+2u*l->margin+(r[i].count-1u)*l->gap>l->region.width)return false;
    }
    return true;
}
esp_err_t eg_keyboard_layout_select(const eg_keyboard_layout_request_t *q,eg_keyboard_layout_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_keyboard_layout_t){0};
    if(!q || !rect_valid(&q->viewport) || !q->font_width || !q->font_height ||
       !q->input_methods || (q->input_methods&~(EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL)))return ESP_ERR_INVALID_ARG;
    bool touch=(q->input_methods&EG_KEYBOARD_TOUCH)!=0;
    eg_keyboard_layout_t l={.region=q->viewport,.font_width=q->font_width,.font_height=q->font_height,
        .min_key_width=q->min_key_width?q->min_key_width:(touch?28:10),
        .min_key_height=q->min_key_height?q->min_key_height:(touch?28:10),
        .margin=touch?4:1,.gap=touch?2:1,.padding=touch?2:1};
    uint16_t cap=q->max_width?q->max_width:640;
    if(l.region.width>cap){l.region.x+=(uint16_t)((l.region.width-cap)/2u);l.region.width=cap;}
    /* Geometry-driven preference; no physical board or resolution table. */
    const uint8_t kinds[]={EG_KEYBOARD_LAYOUT_FULL_QWERTY,EG_KEYBOARD_LAYOUT_STANDARD_QWERTY};
    for(size_t i=0;i<sizeof(kinds)/sizeof(kinds[0]);i++){
        uint8_t count;const row_def_t *r=rows(kinds[i],&count);
        if(fits(&l,r,count)){l.kind=kinds[i];*out=l;return ESP_OK;}
    }
    return ESP_ERR_NOT_SUPPORTED;
}
static const row_def_t *validated(const eg_keyboard_layout_t *l,uint8_t *count)
{
    if(!l){*count=0;return NULL;}
    const row_def_t *r=rows(l->kind,count);
    return fits(l,r,*count)?r:NULL;
}
uint8_t eg_keyboard_layout_count(const eg_keyboard_layout_t *l)
{
    uint8_t n,total=0;const row_def_t *r=validated(l,&n);
    if(r)for(uint8_t i=0;i<n;i++)total+=r[i].count;
    return total;
}
static void row_bounds(const eg_keyboard_layout_t *l,uint8_t rows_count,uint8_t row,uint16_t *top,uint16_t *height)
{
    uint32_t available=l->region.height-2u*l->margin-(rows_count-1u)*l->gap;
    uint32_t begin=available*row/rows_count,end=available*(row+1u)/rows_count;
    *top=(uint16_t)(l->region.y+l->margin+row*l->gap+begin);*height=(uint16_t)(end-begin);
}
/* Geometry for a single key: guarantee all label/target minima, then share
 * the remaining space by integer weights so there are no lost pixels. */
static void key_geometry(const eg_keyboard_layout_t *l,const row_def_t *r,uint8_t nr,uint8_t row,uint8_t col,eg_keyboard_key_t *out)
{
    uint32_t weight,minimum=row_min(l,r,&weight);
    uint32_t extra=l->region.width-2u*l->margin-(r->count-1u)*l->gap-minimum;
    uint32_t before=0,weights=0;
    for(uint8_t i=0;i<col;i++){before+=key_min(l,&r->keys[i]);weights+=r->keys[i].weight;}
    const key_def_t *k=&r->keys[col];
    uint32_t left=before+extra*weights/weight;
    uint32_t right=before+key_min(l,k)+extra*(weights+k->weight)/weight;
    eg_keyboard_key_t result={.rect={.x=(uint16_t)(l->region.x+l->margin+col*l->gap+left),.width=(uint16_t)(right-left)},
        .action=k->action,.row=row,.column=col,.label_cells=k->cells,.character=k->character};
    row_bounds(l,nr,row,&result.rect.y,&result.rect.height);*out=result;
}
bool eg_keyboard_layout_at(const eg_keyboard_layout_t *l,uint8_t index,eg_keyboard_key_t *out)
{
    if(!out)return false;
    *out=(eg_keyboard_key_t){0};
    uint8_t nr;const row_def_t *r=validated(l,&nr);
    if(!r)return false;
    for(uint8_t i=0;i<nr;i++){
        if(index<r[i].count){key_geometry(l,&r[i],nr,i,index,out);return true;}
        index-=r[i].count;
    }
    return false;
}
bool eg_keyboard_layout_hit(const eg_keyboard_layout_t *l,uint16_t x,uint16_t y,uint8_t *index)
{
    if(!index)return false;
    *index=0;
    uint8_t nr;const row_def_t *r=validated(l,&nr);
    if(!r || x<l->region.x || y<l->region.y || x-l->region.x>=l->region.width || y-l->region.y>=l->region.height)return false;
    uint8_t base=0;
    for(uint8_t row=0;row<nr;row++){
        uint16_t top,height;row_bounds(l,nr,row,&top,&height);
        if(y>=top && y-top<height){
            for(uint8_t col=0;col<r[row].count;col++){
                eg_keyboard_key_t k;key_geometry(l,&r[row],nr,row,col,&k);
                if(x>=k.rect.x && x-k.rect.x<k.rect.width){*index=(uint8_t)(base+col);return true;}
            }
            return false;
        }
        base+=r[row].count;
    }
    return false;
}
