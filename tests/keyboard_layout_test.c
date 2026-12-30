#include <assert.h>
#include <string.h>
#include "eg_keyboard_layout.h"

static eg_keyboard_layout_request_t request(uint16_t w,uint16_t h,uint8_t input)
{
    return (eg_keyboard_layout_request_t){.viewport={.width=w,.height=h},.font_width=6,
        .font_height=8,.input_methods=input};
}
static void check_keys(const eg_keyboard_layout_t *l)
{
    uint8_t count=eg_keyboard_layout_count(l),found;
    unsigned letters[26]={0},digits[10]={0},actions[EG_KEYBOARD_KEY_CANCEL+1]={0};
    eg_keyboard_key_t previous={0};
    assert(count==(l->kind==EG_KEYBOARD_LAYOUT_FULL_QWERTY?47:37));
    for(uint8_t i=0;i<count;i++){
        eg_keyboard_key_t k;
        assert(eg_keyboard_layout_at(l,i,&k));
        assert(k.action>EG_KEYBOARD_KEY_NONE&&k.action<=EG_KEYBOARD_KEY_CANCEL);
        ++actions[k.action];
        if(k.action==EG_KEYBOARD_KEY_CHARACTER){
            if(k.character>='a'&&k.character<='z')++letters[k.character-'a'];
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
        assert(eg_keyboard_layout_hit(l,x,y,&found)&&found==i);
        assert(eg_keyboard_layout_hit(l,xe,y,&found)&&found==i);
        assert(eg_keyboard_layout_hit(l,x,ye,&found)&&found==i);
        assert(eg_keyboard_layout_hit(l,xe,ye,&found)&&found==i);
        assert(eg_keyboard_layout_hit(l,(uint16_t)(x+k.rect.width/2),(uint16_t)(y+k.rect.height/2),&found)&&found==i);
        if(i&&k.row==previous.row){
            assert(k.column==previous.column+1&&y==previous.rect.y&&k.rect.height==previous.rect.height);
            assert(x==previous.rect.x+previous.rect.width+l->gap);
            if(l->gap)assert(!eg_keyboard_layout_hit(l,(uint16_t)(x-1),y,&found));
        }else{
            assert(k.column==0&&x==l->region.x+l->margin);
            if(i){
                assert(previous.rect.x+previous.rect.width==l->region.x+l->region.width-l->margin);
                assert(k.row==previous.row+1&&y==previous.rect.y+previous.rect.height+l->gap);
                if(l->gap)assert(!eg_keyboard_layout_hit(l,x,(uint16_t)(y-1),&found));
            }
        }
        if(k.action==EG_KEYBOARD_KEY_SPACE)assert(k.label_cells==5);
        previous=k;
    }
    assert(previous.rect.x+previous.rect.width==l->region.x+l->region.width-l->margin);
    assert(previous.rect.y+previous.rect.height==l->region.y+l->region.height-l->margin);
    for(unsigned i=0;i<26;i++)assert(letters[i]==1);
    for(unsigned i=0;i<10;i++)assert(digits[i]==(unsigned)(l->kind==EG_KEYBOARD_LAYOUT_FULL_QWERTY));
    for(unsigned i=EG_KEYBOARD_KEY_CASE;i<=EG_KEYBOARD_KEY_CANCEL;i++)assert(actions[i]==1);
    const char *order="qwertyuiopasdfghjklzxcvbnm";
    unsigned at=0;
    for(uint8_t i=0;i<count;i++){
        eg_keyboard_key_t k;assert(eg_keyboard_layout_at(l,i,&k));
        if(k.action==EG_KEYBOARD_KEY_CHARACTER&&k.character>='a')assert(k.character==order[at++]);
    }
    assert(at==26);
    eg_keyboard_key_t invalid;
    assert(!eg_keyboard_layout_at(l,count,&invalid)&&invalid.action==EG_KEYBOARD_KEY_NONE);
    assert(!eg_keyboard_layout_hit(l,l->region.x,l->region.y,&found)&&found==0);
    assert(!eg_keyboard_layout_hit(l,(uint16_t)(l->region.x+l->region.width),l->region.y,&found));
}

static void expect(eg_keyboard_layout_request_t q,uint8_t kind)
{
    eg_keyboard_layout_t l;
    esp_err_t result=eg_keyboard_layout_select(&q,&l);
    if(kind==EG_KEYBOARD_LAYOUT_NONE){
        assert(result==ESP_ERR_NOT_SUPPORTED&&l.kind==EG_KEYBOARD_LAYOUT_NONE);
        assert(!eg_keyboard_layout_count(&l));return;
    }
    assert(result==ESP_OK&&l.kind==kind);
    uint16_t cap=q.max_width?q.max_width:640;
    uint16_t w=q.viewport.width>cap?cap:q.viewport.width;
    assert(l.region.width==w&&l.region.height==q.viewport.height);
    assert(l.region.x==q.viewport.x+(q.viewport.width-w)/2u&&l.region.y==q.viewport.y);
    check_keys(&l);
}
int main(void)
{
    expect(request(800,480,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(480,320,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(320,480,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(336,156,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(335,156,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(336,155,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(306,126,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    expect(request(305,126,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(320,125,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(240,240,EG_KEYBOARD_TOUCH|EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(160,128,EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    expect(request(80,160,EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(128,64,EG_KEYBOARD_PHYSICAL),EG_KEYBOARD_LAYOUT_NONE);
    expect(request(1,1,EG_KEYBOARD_TOUCH),EG_KEYBOARD_LAYOUT_NONE);
    eg_keyboard_layout_request_t q=request(801,481,EG_KEYBOARD_TOUCH);
    q.viewport.x=17;q.viewport.y=31;expect(q,EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    q.max_width=320;expect(q,EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    q.max_width=100;expect(q,EG_KEYBOARD_LAYOUT_NONE);
    q=request(240,240,EG_KEYBOARD_TOUCH);q.min_key_width=20;q.min_key_height=26;
    expect(q,EG_KEYBOARD_LAYOUT_STANDARD_QWERTY);
    q=request(320,480,EG_KEYBOARD_TOUCH);q.font_width=35;
    expect(q,EG_KEYBOARD_LAYOUT_NONE);
    q=request(320,480,EG_KEYBOARD_TOUCH);q.font_height=130;
    expect(q,EG_KEYBOARD_LAYOUT_NONE);
    q=request(UINT16_MAX,UINT16_MAX,EG_KEYBOARD_TOUCH);q.max_width=UINT16_MAX;
    expect(q,EG_KEYBOARD_LAYOUT_FULL_QWERTY);
    eg_keyboard_layout_t l;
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
        if(e==ESP_OK)check_keys(&l);else assert(e==ESP_ERR_NOT_SUPPORTED&&!l.kind);
    }
    return 0;
}
