#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "eg_keyboard_layout.h"

static eg_keyboard_layout_request_t request(uint16_t w,uint16_t h,uint8_t input)
{
    return (eg_keyboard_layout_request_t){.viewport={.width=w,.height=h},.font_width=6,
        .font_height=8,.input_methods=input};
}
static void check_keys(const eg_keyboard_layout_t *l)
{
    uint8_t edit_page,pages=eg_keyboard_layout_pages(l,&edit_page),found;
    assert(pages&&edit_page&&edit_page<=pages);
    unsigned letters[26]={0},digits[10]={0},actions[EG_KEYBOARD_KEY_PAGE_PREVIOUS+1]={0};
    const char *order=l->kind==EG_KEYBOARD_LAYOUT_SPLIT_QWERTY?
        "qwertasdfgzxcvyuiophjklbnm":"qwertyuiopasdfghjklzxcvbnm";
    unsigned at=0;
    for(uint8_t page=0;page<pages;page++){
        eg_keyboard_key_t previous={0};
        uint8_t count=eg_keyboard_layout_page_count(l,page);
        assert(count);
        unsigned page_actions[EG_KEYBOARD_KEY_PAGE_PREVIOUS+1]={0};
        if(!page){
            assert(eg_keyboard_layout_count(l)==count);
            if(l->kind==EG_KEYBOARD_LAYOUT_FULL_QWERTY)assert(count==47);
            if(l->kind==EG_KEYBOARD_LAYOUT_STANDARD_QWERTY)assert(count==37);
        }
        for(uint8_t i=0;i<count;i++){
            eg_keyboard_key_t k;
            assert(eg_keyboard_layout_page_at(l,page,i,&k));
            assert(k.action>EG_KEYBOARD_KEY_NONE&&k.action<=EG_KEYBOARD_KEY_PAGE_PREVIOUS);
            ++actions[k.action];++page_actions[k.action];
            if(k.action==EG_KEYBOARD_KEY_CHARACTER){
                if(k.character>='a'&&k.character<='z'){++letters[k.character-'a'];assert(page<edit_page&&at<26&&k.character==order[at++]);}
                else {assert(k.character>='0'&&k.character<='9');++digits[k.character-'0'];}
            }else assert(k.character==(k.action==EG_KEYBOARD_KEY_SPACE?' ':0));
            assert(k.rect.width>=l->min_key_width&&k.rect.height>=l->min_key_height);
            assert(k.rect.width>=(unsigned)k.label_cells*l->font_width+2u*l->padding);
            assert(k.rect.height>=(unsigned)l->font_height+2u*l->padding);
            assert(k.rect.x>=l->region.x+l->margin&&k.rect.y>=l->region.y+l->margin);
            assert((uint32_t)k.rect.x+k.rect.width<=(uint32_t)l->region.x+l->region.width-l->margin);
            assert((uint32_t)k.rect.y+k.rect.height<=(uint32_t)l->region.y+l->region.height-l->margin);
            /* Corners, centre and every inter-key gap agree with lookup. */
            uint16_t x=k.rect.x,y=k.rect.y,xe=(uint16_t)(x+k.rect.width-1),ye=(uint16_t)(y+k.rect.height-1);
            assert(eg_keyboard_layout_page_hit(l,page,x,y,&found)&&found==i);
            assert(eg_keyboard_layout_page_hit(l,page,xe,y,&found)&&found==i);
            assert(eg_keyboard_layout_page_hit(l,page,x,ye,&found)&&found==i);
            assert(eg_keyboard_layout_page_hit(l,page,xe,ye,&found)&&found==i);
            assert(eg_keyboard_layout_page_hit(l,page,(uint16_t)(x+k.rect.width/2),(uint16_t)(y+k.rect.height/2),&found)&&found==i);
            if(i&&k.row==previous.row){
                assert(k.column==previous.column+1&&y==previous.rect.y&&k.rect.height==previous.rect.height);
                assert(x==previous.rect.x+previous.rect.width+l->gap);
                if(l->gap)assert(!eg_keyboard_layout_page_hit(l,page,(uint16_t)(x-1),y,&found));
            }else{
                assert(k.column==0&&x==l->region.x+l->margin);
                if(i){
                    assert(previous.rect.x+previous.rect.width==l->region.x+l->region.width-l->margin);
                    assert(k.row==previous.row+1&&y==previous.rect.y+previous.rect.height+l->gap);
                    if(l->gap)assert(!eg_keyboard_layout_page_hit(l,page,x,(uint16_t)(y-1),&found));
                }
            }
            if(k.action==EG_KEYBOARD_KEY_SPACE)assert(k.label_cells==5||k.label_cells==2);
            previous=k;
        }
        assert(previous.rect.x+previous.rect.width==l->region.x+l->region.width-l->margin);
        assert(previous.rect.y+previous.rect.height==l->region.y+l->region.height-l->margin);
        if(pages>1)assert(page_actions[EG_KEYBOARD_KEY_MORE]==1);
        if(l->kind==EG_KEYBOARD_LAYOUT_PAGED_QWERTY)assert(page_actions[EG_KEYBOARD_KEY_PAGE_NEXT]==1);
        if(l->kind==EG_KEYBOARD_LAYOUT_SPLIT_QWERTY&&page<edit_page){
            assert(page_actions[EG_KEYBOARD_KEY_PAGE_NEXT]==1);
            for(unsigned i=EG_KEYBOARD_KEY_CASE;i<=EG_KEYBOARD_KEY_BACKSPACE;i++)assert(page_actions[i]==1);
            assert(page_actions[EG_KEYBOARD_KEY_SPACE]==1&&page_actions[EG_KEYBOARD_KEY_ENTER]==1);
        }
        eg_keyboard_key_t invalid;
        assert(!eg_keyboard_layout_page_at(l,page,count,&invalid)&&!invalid.action);
        assert(!eg_keyboard_layout_page_hit(l,page,l->region.x,l->region.y,&found)&&!found);
    }
    assert(at==26);
    for(unsigned i=0;i<26;i++)assert(letters[i]==1);
    for(unsigned i=0;i<10;i++)assert(digits[i]==(unsigned)(l->kind==EG_KEYBOARD_LAYOUT_FULL_QWERTY));
    for(unsigned i=EG_KEYBOARD_KEY_CASE;i<=EG_KEYBOARD_KEY_CANCEL;i++)assert(actions[i]>=1);
    if(pages==1){
        for(unsigned i=EG_KEYBOARD_KEY_CASE;i<=EG_KEYBOARD_KEY_CANCEL;i++)assert(actions[i]==1);
        assert(!actions[EG_KEYBOARD_KEY_MORE]);
    }else assert(actions[EG_KEYBOARD_KEY_MORE]>=pages);
    if(l->kind==EG_KEYBOARD_LAYOUT_PAGED_QWERTY||l->kind==EG_KEYBOARD_LAYOUT_SPLIT_QWERTY)
        assert(actions[EG_KEYBOARD_KEY_PAGE_NEXT]>=edit_page);
    eg_keyboard_key_t invalid,first;
    assert(!eg_keyboard_layout_page_count(l,pages));
    assert(!eg_keyboard_layout_page_at(l,pages,0,&invalid)&&!invalid.action);
    assert(!eg_keyboard_layout_page_hit(l,pages,l->region.x,l->region.y,&found)&&!found);
    assert(eg_keyboard_layout_at(l,0,&first)&&eg_keyboard_layout_page_at(l,0,0,&invalid));
    assert(first.action==invalid.action&&first.rect.x==invalid.rect.x);
    assert(eg_keyboard_layout_hit(l,first.rect.x,first.rect.y,&found)&&!found);
}

static void check_modes(const eg_keyboard_layout_t *l)
{
    for(eg_keyboard_mode_t mode=EG_KEYBOARD_MODE_ALPHABET;mode<=EG_KEYBOARD_MODE_DIGITS_ONLY;mode++){
        unsigned chars[128]={0},actions[EG_KEYBOARD_KEY_ALPHABET+1]={0};
        uint8_t edit,pages=eg_keyboard_mode_pages(l,mode,&edit);
        assert(pages&&edit&&edit<=pages);
        assert(mode==EG_KEYBOARD_MODE_ALPHABET||edit<pages);
        for(uint8_t page=0;page<pages;page++){
            uint8_t count=eg_keyboard_mode_page_count(l,mode,page),found;
            assert(count);
            for(uint8_t i=0;i<count;i++){
                eg_keyboard_key_t k;
                assert(eg_keyboard_mode_page_at(l,mode,page,i,&k));
                assert(k.action>EG_KEYBOARD_KEY_NONE&&k.action<=EG_KEYBOARD_KEY_ALPHABET);
                ++actions[k.action];
                char lower[6],upper[6];uint8_t n=eg_keyboard_key_label(&k,false,lower);
                assert(n&&n<=k.label_cells&&strlen(lower)==n);
                assert(eg_keyboard_key_label(&k,true,upper)==n&&strlen(upper)==n);
                if(k.action==EG_KEYBOARD_KEY_CHARACTER){
                    assert(page<edit&&k.character>=32&&k.character<=126);
                    ++chars[(unsigned char)k.character];
                    assert(lower[0]==k.character);
                    assert(upper[0]==(k.character>='a'&&k.character<='z'?k.character-'a'+'A':k.character));
                }
                if(k.action==EG_KEYBOARD_KEY_BACKSPACE)assert(!strcmp(lower,"BS"));
                if(k.action==EG_KEYBOARD_KEY_DELETE)assert(!strcmp(lower,"DEL"));
                if(k.action==EG_KEYBOARD_KEY_PAGE_NEXT)assert(!strcmp(lower,"]"));
                if(k.action==EG_KEYBOARD_KEY_PAGE_PREVIOUS)assert(!strcmp(lower,"["));
                assert(k.rect.width>=l->min_key_width&&k.rect.height>=l->min_key_height);
                assert(k.rect.width>=(unsigned)k.label_cells*l->font_width+2u*l->padding);
                assert(k.rect.height>=(unsigned)l->font_height+2u*l->padding);
                assert(eg_keyboard_mode_page_hit(l,mode,page,k.rect.x,k.rect.y,&found)&&found==i);
                assert(eg_keyboard_mode_page_hit(l,mode,page,(uint16_t)(k.rect.x+k.rect.width-1),
                    (uint16_t)(k.rect.y+k.rect.height-1),&found)&&found==i);
            }
            eg_keyboard_key_t invalid;
            assert(!eg_keyboard_mode_page_at(l,mode,page,count,&invalid)&&!invalid.action);
            assert(!eg_keyboard_mode_page_hit(l,mode,page,l->region.x,l->region.y,&found)&&!found);
        }
        if(mode==EG_KEYBOARD_MODE_ALPHABET)continue;
        for(unsigned c=0;c<128;c++){
            bool is_digit=c>='0'&&c<='9',is_alpha=(c>='A'&&c<='Z')||(c>='a'&&c<='z');
            bool expected=mode==EG_KEYBOARD_MODE_SYMBOLS?(c>=33&&c<=126&&!is_digit&&!is_alpha):is_digit;
            assert(chars[c]==(unsigned)expected);
        }
        assert(actions[EG_KEYBOARD_KEY_BACKSPACE]&&actions[EG_KEYBOARD_KEY_ENTER]&&actions[EG_KEYBOARD_KEY_DELETE]);
        assert(actions[EG_KEYBOARD_KEY_LEFT]&&actions[EG_KEYBOARD_KEY_RIGHT]&&actions[EG_KEYBOARD_KEY_CLEAR]&&actions[EG_KEYBOARD_KEY_CANCEL]);
        if(mode==EG_KEYBOARD_MODE_DIGITS_ONLY){
            assert(!actions[EG_KEYBOARD_KEY_CASE]&&!actions[EG_KEYBOARD_KEY_ALPHABET]&&!actions[EG_KEYBOARD_KEY_NUMERIC]);
            assert(!actions[EG_KEYBOARD_KEY_SYMBOLS]&&!actions[EG_KEYBOARD_KEY_SPACE]);
        }else assert(actions[EG_KEYBOARD_KEY_ALPHABET]&&actions[EG_KEYBOARD_KEY_NUMERIC]&&actions[EG_KEYBOARD_KEY_SYMBOLS]&&actions[EG_KEYBOARD_KEY_SPACE]);
        assert(!eg_keyboard_mode_page_count(l,mode,pages));
    }
    uint8_t edit=99;assert(!eg_keyboard_mode_pages(l,(eg_keyboard_mode_t)255,&edit)&&!edit);
}
static void expect(eg_keyboard_layout_request_t q,uint8_t kind)
{
    eg_keyboard_layout_t l;
    esp_err_t result=eg_keyboard_layout_select(&q,&l);
    if(kind==EG_KEYBOARD_LAYOUT_NONE){
        assert(result==ESP_ERR_NOT_SUPPORTED&&l.kind==EG_KEYBOARD_LAYOUT_NONE);
        assert(!eg_keyboard_layout_count(&l));return;
    }
    if(result!=ESP_OK||l.kind!=kind)fprintf(stderr,"viewport %ux%u font %u input %u: expected %u, got %u (err %d)\n",q.viewport.width,q.viewport.height,q.font_width,q.input_methods,kind,l.kind,(int)result);
    assert(result==ESP_OK&&l.kind==kind);
    uint16_t cap=q.max_width?q.max_width:640;
    uint16_t w=q.viewport.width>cap?cap:q.viewport.width;
    assert(l.region.width==w&&l.region.height==q.viewport.height);
    assert(l.region.x==q.viewport.x+(q.viewport.width-w)/2u&&l.region.y==q.viewport.y);
    check_keys(&l);check_modes(&l);
}
int main(void)
{
    expect(request(800,480,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(480,800,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(480,320,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(320,480,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(336,156,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(335,156,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(336,155,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(306,126,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(305,126,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    expect(request(320,125,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    expect(request(240,240,EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_SPLIT_QWERTY);
    expect(request(160,128,EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(80,160,EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_SPLIT_QWERTY);
    expect(request(128,64,EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_COMPACT_QWERTY);
    expect(request(80,160,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    expect(request(128,160,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    expect(request(128,64,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(156,156,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_SPLIT_QWERTY);
    expect(request(68,66,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    expect(request(65,66,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(1,1,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_NONE);
    eg_keyboard_layout_request_t q=request(801,481,EG_KEYBOARD_TOUCH);
    q.viewport.x=17;q.viewport.y=31;expect(q,EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    q.max_width=320;expect(q,EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    q.max_width=100;expect(q,EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    q=request(240,240,EG_KEYBOARD_TOUCH);q.min_key_width=20;q.min_key_height=26;
    expect(q,EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    q=request(230,180,EG_KEYBOARD_TOUCH);q.min_key_width=20;q.min_key_height=26;q.font_width=10;
    expect(q,EG_KEYBOARD_LAYOUT_COMPACT_QWERTY);
    q=request(320,480,EG_KEYBOARD_TOUCH);q.font_width=35;
    expect(q,EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    q=request(320,480,EG_KEYBOARD_TOUCH);q.font_height=130;
    expect(q,EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    q=request(UINT16_MAX,UINT16_MAX,EG_KEYBOARD_TOUCH);q.max_width=UINT16_MAX;
    expect(q,EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    eg_keyboard_layout_t l;
    uint8_t edit_page;
    q=request(68,66,EG_KEYBOARD_TOUCH);
    assert(eg_keyboard_layout_select(&q,&l)==ESP_OK);
    assert(eg_keyboard_layout_pages(&l,&edit_page)==19&&edit_page==13);
    q=request(128,160,EG_KEYBOARD_TOUCH);
    assert(eg_keyboard_layout_select(&q,&l)==ESP_OK);
    assert(eg_keyboard_layout_pages(&l,&edit_page)==4&&edit_page==3);
    q=request(320,480,0);assert(eg_keyboard_layout_select(&q,&l)==ESP_ERR_INVALID_ARG&&!l.kind);
    q.input_methods=4;assert(eg_keyboard_layout_select(&q,&l)==ESP_ERR_INVALID_ARG&&!l.kind);
    q=request(320,480,EG_KEYBOARD_TOUCH);q.viewport.x=65530;
    assert(eg_keyboard_layout_select(&q,&l)==ESP_ERR_INVALID_ARG&&!l.kind);
    q=request(320,480,EG_KEYBOARD_TOUCH);q.font_width=0;
    assert(eg_keyboard_layout_select(&q,&l)==ESP_ERR_INVALID_ARG&&!l.kind);
    assert(eg_keyboard_layout_select(NULL,&l)==ESP_ERR_INVALID_ARG&&!l.kind);
    assert(eg_keyboard_layout_select(&q,NULL)==ESP_ERR_INVALID_ARG);
    assert(eg_keyboard_layout_count(NULL)==0);
    l=(eg_keyboard_layout_t){.kind=EG_KEYBOARD_LAYOUT_FULL_QWERTY};
    assert(eg_keyboard_layout_count(&l)==0);
    eg_keyboard_key_t key;uint8_t index;
    assert(!eg_keyboard_layout_at(&l,0,&key)&&!key.action);
    assert(!eg_keyboard_layout_hit(&l,0,0,&index)&&!index);
    /* Vary odd dimensions and input combinations, including fit failures. */
    for(unsigned i=0;i<100;i++){
        q=request((uint16_t)(80+i*7),(uint16_t)(60+i*5),(i%2)?EG_KEYBOARD_TOUCH:EG_KEYBOARD_PHYSICAL);
        q.viewport.x=3;q.viewport.y=5;q.font_width=(uint8_t)(5+i%4);
        esp_err_t e=eg_keyboard_layout_select(&q,&l);
        if(e==ESP_OK){check_keys(&l);check_modes(&l);}else assert(e==ESP_ERR_NOT_SUPPORTED&&!l.kind);
    }
    return 0;
}
