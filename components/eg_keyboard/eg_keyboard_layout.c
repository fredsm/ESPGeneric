#include "eg_keyboard_layout.h"
#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(eg_keyboard_layout_t)<=16,"keyboard geometry state budget");
_Static_assert(sizeof(eg_keyboard_key_t)<=14,"keyboard key result budget");

/* Semantic definitions stay in flash. label_cells covers the fallback
 * labels (Aa, 123, #+=, BS, DEL, <, >, Space/SP, ENT, CLR, X, + and
 * single-cell page navigation glyphs). The renderer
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
/* Compact keeps all letters on one page; the secondary page holds the
 * less frequently used controls. Split preserves left/right QWERTY groups. */
static const key_def_t compact_footer[]={KEY(NUMERIC,3,3),KEY(SYMBOLS,3,3),SPACE,KEY(ENTER,4,3),KEY(MORE,2,1)};
static const row_def_t compact[]={ROW(qwerty),{asdf,9},ROW(standard_lower),ROW(compact_footer)};
static const key_def_t split_controls[]={KEY(CASE,2,2),KEY(NUMERIC,2,3),KEY(SYMBOLS,2,3),KEY(BACKSPACE,2,2)};
static const key_def_t split_footer[]={{EG_KEYBOARD_KEY_SPACE,3,2,' '},KEY(ENTER,2,3),KEY(PAGE_NEXT,2,1),KEY(MORE,2,1)};
static const row_def_t split_left[]={{qwerty,5},{asdf,5},{standard_lower+1,4},ROW(split_controls),ROW(split_footer)};
static const row_def_t split_right[]={{qwerty+5,5},{asdf+5,4},{standard_lower+5,3},ROW(split_controls),ROW(split_footer)};
static const key_def_t edit_1[]={KEY(LEFT,2,1),KEY(RIGHT,2,1),KEY(DELETE,2,3)};
static const key_def_t edit_2[]={KEY(CLEAR,2,3),KEY(CANCEL,2,1),KEY(MORE,2,1)};
static const row_def_t edit[]={ROW(edit_1),ROW(edit_2)};
/* Narrow fallback: row slices into immutable sequences, no generated keys.
 * SP is the short Space label. MORE, next and previous use single cells. */
static const key_def_t ordered[]={CH('q'),CH('w'),CH('e'),CH('r'),CH('t'),CH('y'),CH('u'),CH('i'),CH('o'),CH('p'),
    CH('a'),CH('s'),CH('d'),CH('f'),CH('g'),CH('h'),CH('j'),CH('k'),CH('l'),CH('z'),CH('x'),CH('c'),CH('v'),CH('b'),CH('n'),CH('m')};
static const key_def_t narrow_edit[]={KEY(CASE,2,2),KEY(NUMERIC,2,3),KEY(SYMBOLS,2,3),KEY(BACKSPACE,2,2),
    {EG_KEYBOARD_KEY_SPACE,2,2,' '},KEY(ENTER,2,3),KEY(DELETE,2,3),KEY(LEFT,2,1),KEY(RIGHT,2,1),KEY(CLEAR,2,3),KEY(CANCEL,2,1)};
static const key_def_t narrow_nav[]={KEY(PAGE_NEXT,2,1),KEY(MORE,2,1),KEY(PAGE_PREVIOUS,2,1)};
/* Numeric keypad is preferred where it fits; all other regions use
 * the same bounded grid/page engine. All 32 ASCII punctuation characters
 * are represented exactly once in the symbols data sequence. */
static const key_def_t keypad[]={CH('7'),CH('8'),CH('9'),CH('4'),CH('5'),CH('6'),CH('1'),CH('2'),CH('3'),CH('0')};
static const key_def_t keypad_bottom[]={CH('0'),KEY(BACKSPACE,2,2),KEY(ENTER,2,3),KEY(MORE,2,1)};
static const key_def_t keypad_small_bottom[]={CH('0'),KEY(BACKSPACE,2,2),KEY(MORE,2,1)};
static const key_def_t keypad_switch[]={KEY(ALPHABET,2,3),KEY(SYMBOLS,2,3),CH('0'),KEY(BACKSPACE,2,2)};
static const key_def_t keypad_finish[]={KEY(ENTER,2,3),KEY(MORE,2,1)};
static const row_def_t keypad_full[]={{keypad,3},{keypad+3,3},{keypad+6,3},ROW(keypad_switch),ROW(keypad_finish)};
static const row_def_t keypad_compact[]={{keypad,3},{keypad+3,3},{keypad+6,3},ROW(keypad_bottom)};
static const row_def_t keypad_small[]={{keypad,3},{keypad+3,3},{keypad+6,3},ROW(keypad_small_bottom)};
static const key_def_t symbols[]={CH('!'),CH('"'),CH('#'),CH('$'),CH('%'),CH('&'),CH('\''),CH('('),CH(')'),
    CH('*'),CH('+'),CH(','),CH('-'),CH('.'),CH('/'),CH(':'),CH(';'),CH('<'),CH('='),CH('>'),CH('?'),CH('@'),
    CH('['),CH('\\'),CH(']'),CH('^'),CH('_'),CH('`'),CH('{'),CH('|'),CH('}'),CH('~')};
static const key_def_t mode_edit[]={KEY(ALPHABET,2,3),KEY(NUMERIC,2,3),KEY(SYMBOLS,2,3),
    KEY(BACKSPACE,2,2),{EG_KEYBOARD_KEY_SPACE,2,2,' '},KEY(ENTER,2,3),KEY(DELETE,2,3),
    KEY(LEFT,2,1),KEY(RIGHT,2,1),KEY(CLEAR,2,3),KEY(CANCEL,2,1)};
/* For wider symbol grids keep frequently used edit/switch actions in
 * the navigation row. The narrow fallback still exposes them in MORE. */
static const key_def_t symbol_nav[]={KEY(PAGE_NEXT,2,1),KEY(MORE,2,1),KEY(PAGE_PREVIOUS,2,1),
    KEY(BACKSPACE,2,2),KEY(ENTER,2,3),KEY(ALPHABET,2,3),KEY(NUMERIC,2,3)};
static const key_def_t digits_edit[]={KEY(BACKSPACE,2,2),KEY(ENTER,2,3),KEY(DELETE,2,3),
    KEY(LEFT,2,1),KEY(RIGHT,2,1),KEY(CLEAR,2,3),KEY(CANCEL,2,1)};
#undef CH
#undef KEY
#undef SPACE
#undef ROW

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
/* At most five row descriptors on the stack; no per-key array or allocation. */
typedef struct { row_def_t rows[5]; uint8_t count; } page_rows_t;
static bool grid_dimensions(const eg_keyboard_layout_t *l,uint8_t max_cols,uint8_t max_rows,uint8_t *cols,uint8_t *data_rows)
{
    /* Worst-case three-cell label on edit pages. Test every page's
     * constraints before choosing the layout, not just alphabet keys. */
    uint32_t w=max32(l->min_key_width,3u*l->font_width+2u*l->padding);
    uint32_t h=max32(l->min_key_height,(uint32_t)l->font_height+2u*l->padding);
    *cols=0;*data_rows=0;
    for(uint8_t c=max_cols;c>=2;c--){
        if(c*w+2u*l->margin+(c-1u)*l->gap<=l->region.width){*cols=c;break;}
    }
    for(uint8_t r=max_rows;r>=2;r--){
        if(r*h+2u*l->margin+(r-1u)*l->gap<=l->region.height){*data_rows=(uint8_t)(r-1u);break;}
    }
    return *cols&&*data_rows;
}
static bool narrow_dimensions(const eg_keyboard_layout_t *l,uint8_t *cols,uint8_t *rows)
{ return grid_dimensions(l,4,4,cols,rows); }
static uint8_t ceil_div(uint8_t n,uint8_t d){return (uint8_t)((n+d-1u)/d);}
static uint8_t page_info(const eg_keyboard_layout_t *l,uint8_t *first_edit)
{
    *first_edit=0;
    if(!l || !rect_valid(&l->region) || !l->font_width || !l->font_height ||
        !l->min_key_width || !l->min_key_height)return 0;
    switch(l->kind){
    case EG_KEYBOARD_LAYOUT_FULL_QWERTY:*first_edit=1;return 1;
    case EG_KEYBOARD_LAYOUT_STANDARD_QWERTY:*first_edit=1;return 1;
    case EG_KEYBOARD_LAYOUT_COMPACT_QWERTY:*first_edit=1;return 2;
    case EG_KEYBOARD_LAYOUT_SPLIT_QWERTY:*first_edit=2;return 3;
    case EG_KEYBOARD_LAYOUT_PAGED_QWERTY:{
        uint8_t c,r;if(!narrow_dimensions(l,&c,&r))return 0;
        uint8_t capacity=(uint8_t)(c*r);
        *first_edit=ceil_div((uint8_t)(sizeof(ordered)/sizeof(ordered[0])),capacity);
        return (uint8_t)(*first_edit+ceil_div((uint8_t)(sizeof(narrow_edit)/sizeof(narrow_edit[0])),capacity));
    }
    default:return 0;
    }
}
static bool page_rows(const eg_keyboard_layout_t *l,uint8_t page,page_rows_t *out)
{
    uint8_t first_edit;
    if(page>=page_info(l,&first_edit))return false;
    const row_def_t *r=NULL;size_t n=0;
    switch(l->kind){
    case EG_KEYBOARD_LAYOUT_FULL_QWERTY:r=full;n=sizeof(full)/sizeof(full[0]);break;
    case EG_KEYBOARD_LAYOUT_STANDARD_QWERTY:r=standard;n=sizeof(standard)/sizeof(standard[0]);break;
    case EG_KEYBOARD_LAYOUT_COMPACT_QWERTY:
        if(!page){r=compact;n=sizeof(compact)/sizeof(compact[0]);}else{r=edit;n=sizeof(edit)/sizeof(edit[0]);}break;
    case EG_KEYBOARD_LAYOUT_SPLIT_QWERTY:
        if(page<first_edit){r=page?split_right:split_left;n=sizeof(split_left)/sizeof(split_left[0]);}
        else{r=edit;n=sizeof(edit)/sizeof(edit[0]);}break;
    case EG_KEYBOARD_LAYOUT_PAGED_QWERTY:{
        uint8_t c,d;if(!narrow_dimensions(l,&c,&d))return false;
        const bool editing=page>=first_edit;
        const key_def_t *seq=editing?narrow_edit:ordered;
        uint8_t length=editing?(uint8_t)(sizeof(narrow_edit)/sizeof(narrow_edit[0])):(uint8_t)(sizeof(ordered)/sizeof(ordered[0]));
        uint8_t offset=(uint8_t)((editing?page-first_edit:page)*c*d);
        out->count=0;
        for(uint8_t row=0;row<d && offset<length;row++){
            uint8_t remain=(uint8_t)(length-offset),take=remain<c?remain:c;
            out->rows[out->count++]=(row_def_t){seq+offset,take};offset+=take;
        }
        out->rows[out->count++]=(row_def_t){narrow_nav,c>=3?3:2};
        return fits(l,out->rows,out->count);
    }
    default:return false;
    }
    out->count=(uint8_t)n;
    for(uint8_t i=0;i<out->count;i++)out->rows[i]=r[i];
    return fits(l,out->rows,out->count);
}
uint8_t eg_keyboard_layout_pages(const eg_keyboard_layout_t *l,uint8_t *first_edit)
{
    uint8_t edit_page,total=page_info(l,&edit_page);
    page_rows_t r;
    for(uint8_t i=0;i<total;i++)if(!page_rows(l,i,&r)){total=0;break;}
    if(first_edit)*first_edit=total?edit_page:0;
    return total;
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
    const uint8_t kinds[]={EG_KEYBOARD_LAYOUT_FULL_QWERTY,EG_KEYBOARD_LAYOUT_STANDARD_QWERTY,
        EG_KEYBOARD_LAYOUT_COMPACT_QWERTY,EG_KEYBOARD_LAYOUT_SPLIT_QWERTY,EG_KEYBOARD_LAYOUT_PAGED_QWERTY};
    for(size_t i=0;i<sizeof(kinds)/sizeof(kinds[0]);i++){
        l.kind=kinds[i];
        if(eg_keyboard_layout_pages(&l,NULL)){*out=l;return ESP_OK;}
    }
    return ESP_ERR_NOT_SUPPORTED;
}
/* A small derived description; no heap or session-owned key table. */
typedef struct {
    const key_def_t *data,*controls;
    const row_def_t *fixed;
    uint8_t data_length,control_length,cols,rows,first_edit,fixed_rows;
} mode_grid_t;
static bool mode_grid(const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode,mode_grid_t *g)
{
    *g=(mode_grid_t){0};
    uint8_t edit;
    if(!page_info(l,&edit)||mode<EG_KEYBOARD_MODE_NUMERIC||mode>EG_KEYBOARD_MODE_DIGITS_ONLY)return false;
    const bool digits_only=mode==EG_KEYBOARD_MODE_DIGITS_ONLY;
    g->controls=digits_only?digits_edit:mode_edit;
    g->control_length=digits_only?(uint8_t)(sizeof(digits_edit)/sizeof(digits_edit[0])):(uint8_t)(sizeof(mode_edit)/sizeof(mode_edit[0]));
    if(mode==EG_KEYBOARD_MODE_SYMBOLS){
        g->data=symbols;g->data_length=(uint8_t)(sizeof(symbols)/sizeof(symbols[0]));
    }else{
        g->data=keypad;g->data_length=10;
        if(!digits_only&&fits(l,keypad_full,5)){g->fixed=keypad_full;g->fixed_rows=5;}
        else if(fits(l,keypad_compact,4)){g->fixed=keypad_compact;g->fixed_rows=4;}
        else if(fits(l,keypad_small,4)){g->fixed=keypad_small;g->fixed_rows=4;}
    }
    if(!grid_dimensions(l,mode==EG_KEYBOARD_MODE_SYMBOLS?10:3,5,&g->cols,&g->rows))return false;
    g->first_edit=g->fixed?1:ceil_div(g->data_length,(uint8_t)(g->cols*g->rows));
    return true;
}
static bool mode_rows(const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode,uint8_t page,page_rows_t *out)
{
    if(mode==EG_KEYBOARD_MODE_ALPHABET)return page_rows(l,page,out);
    mode_grid_t g;if(!mode_grid(l,mode,&g))return false;
    const uint8_t capacity=(uint8_t)(g.cols*g.rows);
    if(page>=g.first_edit+ceil_div(g.control_length,capacity))return false;
    if(g.fixed&&page==0){
        out->count=g.fixed_rows;
        for(uint8_t i=0;i<out->count;i++)out->rows[i]=g.fixed[i];
    }else{
        const bool editing=page>=g.first_edit;
        const key_def_t *seq=editing?g.controls:g.data;
        uint8_t length=editing?g.control_length:g.data_length;
        uint8_t offset=(uint8_t)((editing?page-g.first_edit:page)*capacity);
        out->count=0;
        for(uint8_t row=0;row<g.rows&&offset<length;row++){
            uint8_t remain=(uint8_t)(length-offset),take=remain<g.cols?remain:g.cols;
            out->rows[out->count++]=(row_def_t){seq+offset,take};offset+=take;
        }
        if(mode==EG_KEYBOARD_MODE_SYMBOLS&&!editing&&g.cols>=4)
            out->rows[out->count++]=(row_def_t){symbol_nav,g.cols<7?g.cols:7};
        else out->rows[out->count++]=(row_def_t){narrow_nav,g.cols>=3?3:2};
    }
    return fits(l,out->rows,out->count);
}
uint8_t eg_keyboard_mode_pages(const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode,uint8_t *first_edit)
{
    if(mode==EG_KEYBOARD_MODE_ALPHABET)return eg_keyboard_layout_pages(l,first_edit);
    if(first_edit)*first_edit=0;
    mode_grid_t g;if(!mode_grid(l,mode,&g))return 0;
    uint8_t total=(uint8_t)(g.first_edit+ceil_div(g.control_length,(uint8_t)(g.cols*g.rows)));
    page_rows_t r;
    for(uint8_t i=0;i<total;i++)if(!mode_rows(l,mode,i,&r))return 0;
    if(first_edit)*first_edit=g.first_edit;
    return total;
}
uint8_t eg_keyboard_mode_page_count(const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode,uint8_t page)
{
    page_rows_t r;uint8_t total=0;
    if(mode_rows(l,mode,page,&r))for(uint8_t i=0;i<r.count;i++)total+=r.rows[i].count;
    return total;
}
uint8_t eg_keyboard_layout_page_count(const eg_keyboard_layout_t *l,uint8_t page)
{ return eg_keyboard_mode_page_count(l,EG_KEYBOARD_MODE_ALPHABET,page); }
uint8_t eg_keyboard_layout_count(const eg_keyboard_layout_t *l)
{ return eg_keyboard_layout_page_count(l,0); }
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
bool eg_keyboard_mode_page_at(const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode,uint8_t page,uint8_t index,eg_keyboard_key_t *out)
{
    if(!out)return false;
    *out=(eg_keyboard_key_t){0};
    page_rows_t p;if(!mode_rows(l,mode,page,&p))return false;
    uint8_t nr=p.count;const row_def_t *r=p.rows;
    for(uint8_t i=0;i<nr;i++){
        if(index<r[i].count){key_geometry(l,&r[i],nr,i,index,out);return true;}
        index-=r[i].count;
    }
    return false;
}
bool eg_keyboard_mode_page_hit(const eg_keyboard_layout_t *l,eg_keyboard_mode_t mode,uint8_t page,uint16_t x,uint16_t y,uint8_t *index)
{
    if(!index)return false;
    *index=0;
    page_rows_t p;if(!mode_rows(l,mode,page,&p))return false;
    uint8_t nr=p.count;const row_def_t *r=p.rows;
    if(x<l->region.x || y<l->region.y || x-l->region.x>=l->region.width || y-l->region.y>=l->region.height)return false;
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
bool eg_keyboard_layout_page_at(const eg_keyboard_layout_t *l,uint8_t page,uint8_t index,eg_keyboard_key_t *out)
{ return eg_keyboard_mode_page_at(l,EG_KEYBOARD_MODE_ALPHABET,page,index,out); }
bool eg_keyboard_layout_page_hit(const eg_keyboard_layout_t *l,uint8_t page,uint16_t x,uint16_t y,uint8_t *index)
{ return eg_keyboard_mode_page_hit(l,EG_KEYBOARD_MODE_ALPHABET,page,x,y,index); }
bool eg_keyboard_layout_at(const eg_keyboard_layout_t *l,uint8_t index,eg_keyboard_key_t *out)
{ return eg_keyboard_layout_page_at(l,0,index,out); }
bool eg_keyboard_layout_hit(const eg_keyboard_layout_t *l,uint16_t x,uint16_t y,uint8_t *index)
{ return eg_keyboard_layout_page_hit(l,0,x,y,index); }
uint8_t eg_keyboard_key_label(const eg_keyboard_key_t *key,bool uppercase,char out[6])
{
    if(!out)return 0;
    out[0]=0;
    if(!key)return 0;
    const char *label=NULL;
    switch(key->action){
    case EG_KEYBOARD_KEY_CHARACTER:
        if((unsigned char)key->character<32||(unsigned char)key->character>126||key->label_cells<1)return 0;
        out[0]=uppercase&&key->character>='a'&&key->character<='z'?(char)(key->character-'a'+'A'):key->character;
        out[1]=0;return 1;
    case EG_KEYBOARD_KEY_CASE:label=uppercase?"AA":"Aa";break;
    case EG_KEYBOARD_KEY_NUMERIC:label="123";break;
    case EG_KEYBOARD_KEY_SYMBOLS:label="#+=";break;
    case EG_KEYBOARD_KEY_BACKSPACE:label="BS";break;
    case EG_KEYBOARD_KEY_DELETE:label="DEL";break;
    case EG_KEYBOARD_KEY_LEFT:label="<";break;
    case EG_KEYBOARD_KEY_RIGHT:label=">";break;
    case EG_KEYBOARD_KEY_SPACE:label=key->label_cells>=5?"Space":"SP";break;
    case EG_KEYBOARD_KEY_ENTER:label="ENT";break;
    case EG_KEYBOARD_KEY_CLEAR:label="CLR";break;
    case EG_KEYBOARD_KEY_CANCEL:label="X";break;
    case EG_KEYBOARD_KEY_MORE:label="+";break;
    case EG_KEYBOARD_KEY_PAGE_NEXT:label="]";break;
    case EG_KEYBOARD_KEY_PAGE_PREVIOUS:label="[";break;
    case EG_KEYBOARD_KEY_ALPHABET:label="ABC";break;
    default:return 0;
    }
    size_t n=strlen(label);
    if(n>key->label_cells)return 0;
    memcpy(out,label,n+1);return (uint8_t)n;
}
