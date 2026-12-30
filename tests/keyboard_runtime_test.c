#include <assert.h>
#include <string.h>
#include "eg_keyboard.h"

static eg_keyboard_t keyboard;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static char work[10],result[10];
static uint32_t token;
static unsigned checks;

static esp_err_t validator(void *context,const char *text,uint16_t len)
{
    assert(context==&checks);++checks;
    assert(text[len]==0);
    assert(eg_keyboard_active(&keyboard));
    assert(eg_keyboard_insert(&keyboard,token,'!')==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_cancel(&keyboard,token)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_mode_reset_page(&keyboard,token)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_activate(&keyboard,token,NULL,0)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_shutdown(&keyboard)==ESP_ERR_INVALID_STATE);
    return len==3 ? ESP_OK : ESP_ERR_INVALID_ARG;
}
static eg_keyboard_request_t request(void)
{
    return (eg_keyboard_request_t){.workspace=work,.destination=result,
        .workspace_capacity=sizeof(work),.destination_capacity=sizeof(result),
        .maximum=7,.initial=result,.initial_length=3,.sensitive=true,
        .validate=validator,.context=&checks};
}
static void view(const char *expected,uint16_t cursor)
{
    eg_keyboard_view_t v;
    assert(eg_keyboard_view(&keyboard,token,&v)==ESP_OK);
    assert(v.length==strlen(expected)&&v.cursor==cursor&&v.maximum==7&&v.sensitive);
    assert(strcmp(v.text,expected)==0);
}
static void wiped(void)
{
    for(unsigned n=0;n<8;n++)assert(work[n]==0);
    assert(work[8]=='W'&&work[9]=='W');
    assert(result[8]=='R'&&result[9]=='R');
}
static void seed(void)
{
    memset(work,'W',sizeof(work));memset(result,'R',sizeof(result));
    memcpy(result,"abc",4);
}
static eg_keyboard_mode_view_t mode_view(const eg_keyboard_layout_t *l,uint8_t mode,bool upper,uint8_t page)
{
    eg_keyboard_mode_view_t v;
    assert(eg_keyboard_mode_view(&keyboard,token,l,&v)==ESP_OK);
    assert(v.mode==mode&&v.uppercase==upper&&v.page==page);
    return v;
}
static esp_err_t press(const eg_keyboard_layout_t *l,uint8_t action,char c)
{
    eg_keyboard_mode_view_t v;
    assert(eg_keyboard_mode_view(&keyboard,token,l,&v)==ESP_OK);
    uint8_t n=eg_keyboard_mode_page_count(l,(eg_keyboard_mode_t)v.mode,v.page);
    for(uint8_t i=0;i<n;i++){
        eg_keyboard_key_t key;
        assert(eg_keyboard_mode_page_at(l,(eg_keyboard_mode_t)v.mode,v.page,i,&key));
        if(key.action==action&&(action!=EG_KEYBOARD_KEY_CHARACTER||key.character==c))
            return eg_keyboard_activate(&keyboard,token,l,i);
    }
    assert(!"required key not on current page");return ESP_ERR_INVALID_ARG;
}
static void test_modes(void)
{
    eg_keyboard_layout_request_t q={.viewport={.width=800,.height=480},.font_width=6,.font_height=8,.input_methods=EG_KEYBOARD_TOUCH};
    eg_keyboard_layout_t l;
    assert(eg_keyboard_layout_select(&q,&l)==ESP_OK);
    seed();eg_keyboard_request_t r=request();r.initial=NULL;r.initial_length=0;r.validate=NULL;r.allow_empty=true;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,false,0);
    assert(eg_keyboard_activate(&keyboard,token,&l,255)==ESP_ERR_INVALID_ARG);view("",0);
    assert(press(&l,EG_KEYBOARD_KEY_CASE,0)==ESP_OK);
    assert(eg_keyboard_insert(&keyboard,token,'z')==ESP_OK);view("z",1);
    assert(press(&l,EG_KEYBOARD_KEY_CLEAR,0)==ESP_OK);view("",0);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'q')==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'w')==ESP_OK);view("QW",2);
    assert(press(&l,EG_KEYBOARD_KEY_NUMERIC,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_NUMERIC,true,0);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'7')==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_SYMBOLS,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_SYMBOLS,true,0);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'+')==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_ALPHABET,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,true,0);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'e')==ESP_OK);view("QW7+E",5);
    assert(press(&l,EG_KEYBOARD_KEY_LEFT,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_DELETE,0)==ESP_OK);view("QW7+",4);
    assert(press(&l,EG_KEYBOARD_KEY_BACKSPACE,0)==ESP_OK);view("QW7",3);
    assert(press(&l,EG_KEYBOARD_KEY_SPACE,0)==ESP_OK);view("QW7 ",4);
    assert(press(&l,EG_KEYBOARD_KEY_ENTER,0)==ESP_OK&&!strcmp(result,"QW7 "));wiped();
    /* A new session defaults lowercase. Narrow pages retain case and the
     * original data page across MORE, then wrap within each group. */
    q.viewport.width=68;q.viewport.height=66;
    assert(eg_keyboard_layout_select(&q,&l)==ESP_OK&&l.kind==EG_KEYBOARD_LAYOUT_PAGED_QWERTY);
    seed();uint32_t old=token;assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    assert(eg_keyboard_activate(&keyboard,old,&l,0)==ESP_ERR_INVALID_STATE);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,false,0);
    assert(press(&l,EG_KEYBOARD_KEY_PAGE_NEXT,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,false,1);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    eg_keyboard_mode_view_t v=mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,false,13);
    assert(v.first_edit==13&&v.pages==19);
    assert(press(&l,EG_KEYBOARD_KEY_CASE,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,true,1);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'e')==ESP_OK);view("E",1);
    for(unsigned i=0;i<12;i++)assert(press(&l,EG_KEYBOARD_KEY_PAGE_NEXT,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,true,0);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_NUMERIC,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_NUMERIC,true,0);
    assert(press(&l,EG_KEYBOARD_KEY_PAGE_NEXT,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'9')==ESP_OK);view("E9",2);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_ALPHABET,0)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,true,0);
    assert(press(&l,EG_KEYBOARD_KEY_PAGE_NEXT,0)==ESP_OK);
    assert(eg_keyboard_mode_reset_page(&keyboard,token)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_ALPHABET,true,0);
    events.dispatching=true;
    assert(eg_keyboard_activate(&keyboard,token,&l,0)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_mode_reset_page(&keyboard,token)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(eg_keyboard_cancel(&keyboard,token)==ESP_OK&&!strcmp(result,"abc"));wiped();
    /* Specialized digit-only sessions reject invalid input before mutation,
     * including direct editor calls. Leading zeros are literal text. */
    seed();r=request();r.initial_mode=EG_KEYBOARD_MODE_DIGITS_ONLY;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_ERR_INVALID_ARG&&!token&&work[0]=='W');
    r.initial_mode=255;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_ERR_INVALID_ARG&&!token&&work[0]=='W');
    r.initial_mode=EG_KEYBOARD_MODE_DIGITS_ONLY;r.initial="00";r.initial_length=2;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_DIGITS_ONLY,false,0);
    assert(eg_keyboard_insert(&keyboard,token,'a')==ESP_ERR_INVALID_ARG);
    assert(eg_keyboard_insert(&keyboard,token,' ')==ESP_ERR_INVALID_ARG);view("00",2);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_ENTER,0)==ESP_ERR_INVALID_ARG);view("00",2);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_CHARACTER,'7')==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    assert(press(&l,EG_KEYBOARD_KEY_ENTER,0)==ESP_OK&&!strcmp(result,"007"));wiped();
    assert(eg_keyboard_activate(&keyboard,token,&l,0)==ESP_ERR_INVALID_STATE);
    seed();r=request();r.initial_mode=EG_KEYBOARD_MODE_SYMBOLS;r.validate=NULL;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_SYMBOLS,false,0);
    assert(eg_keyboard_cancel(&keyboard,token)==ESP_OK);wiped();
    q.viewport.width=100;q.viewport.height=160;
    assert(eg_keyboard_layout_select(&q,&l)==ESP_OK);
    seed();r=request();r.initial_mode=EG_KEYBOARD_MODE_NUMERIC;r.validate=NULL;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    mode_view(&l,EG_KEYBOARD_MODE_NUMERIC,false,0);
    assert(press(&l,EG_KEYBOARD_KEY_MORE,0)==ESP_OK);
    v=mode_view(&l,EG_KEYBOARD_MODE_NUMERIC,false,1);
    assert(v.first_edit==1);
    assert(press(&l,EG_KEYBOARD_KEY_CANCEL,0)==ESP_OK&&!strcmp(result,"abc"));wiped();
}
int main(void)
{
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_UI));
    assert(eg_keyboard_init(&keyboard,&caps,&events)==ESP_ERR_INVALID_STATE);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_UI|EG_CAP_KEYBOARD));
    seed();eg_keyboard_request_t r=request();
    assert(eg_keyboard_init(&keyboard,&caps,&events)==ESP_OK); /* no display/UI provider */
    assert(!(caps.ready&EG_CAP_KEYBOARD));
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_ERR_INVALID_STATE&&token==0);
    assert(eg_keyboard_shutdown(&keyboard)==ESP_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_UI,true));
    assert(eg_keyboard_init(&keyboard,&caps,&events)==ESP_OK);
    assert(caps.ready&EG_CAP_KEYBOARD);
    assert(eg_keyboard_init(&keyboard,&caps,&events)==ESP_ERR_INVALID_STATE);
    eg_keyboard_request_t bad=r;bad.workspace_capacity=7;
    assert(eg_keyboard_open(&keyboard,&bad,&token)==ESP_ERR_INVALID_ARG&&token==0);
    bad=r;bad.destination=work+1;
    assert(eg_keyboard_open(&keyboard,&bad,&token)==ESP_ERR_INVALID_ARG);
    bad=r;bad.initial=work;
    assert(eg_keyboard_open(&keyboard,&bad,&token)==ESP_ERR_INVALID_ARG);
    bad=r;bad.initial="a\nb";
    assert(eg_keyboard_open(&keyboard,&bad,&token)==ESP_ERR_INVALID_ARG);
    bad=r;bad.initial_length=8;
    assert(eg_keyboard_open(&keyboard,&bad,&token)==ESP_ERR_INVALID_ARG);
    assert(strcmp(result,"abc")==0&&work[0]=='W');
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK&&token==1);
    view("abc",3);uint32_t rejected=9;
    assert(eg_keyboard_open(&keyboard,&r,&rejected)==ESP_ERR_INVALID_STATE&&rejected==0);
    assert(eg_keyboard_cursor(&keyboard,token,1)==ESP_OK);
    assert(eg_keyboard_insert(&keyboard,token,'X')==ESP_OK);view("aXbc",2);
    assert(eg_keyboard_confirm(&keyboard,token)==ESP_ERR_INVALID_ARG&&checks==1);
    assert(strcmp(result,"abc")==0);view("aXbc",2);
    assert(eg_keyboard_delete(&keyboard,token)==ESP_OK);view("aXc",2);
    assert(eg_keyboard_backspace(&keyboard,token)==ESP_OK);view("ac",1);
    assert(eg_keyboard_insert(&keyboard,token,'Y')==ESP_OK);view("aYc",2);
    assert(eg_keyboard_cursor(&keyboard,token,9)==ESP_ERR_INVALID_ARG);
    assert(eg_keyboard_insert(&keyboard,token,'\0')==ESP_ERR_INVALID_ARG);
    assert(eg_keyboard_insert(&keyboard,token,(char)0xff)==ESP_ERR_INVALID_ARG);
    events.dispatching=true;
    assert(eg_keyboard_clear(&keyboard,token)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_confirm(&keyboard,token)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_shutdown(&keyboard)==ESP_ERR_INVALID_STATE);
    events.dispatching=false;
    assert(eg_keyboard_confirm(&keyboard,token)==ESP_OK&&checks==2);
    assert(strcmp(result,"aYc")==0&&!eg_keyboard_active(&keyboard));wiped();
    assert(eg_keyboard_insert(&keyboard,token,'a')==ESP_ERR_INVALID_STATE);
    eg_keyboard_view_t out;
    assert(eg_keyboard_view(&keyboard,token,&out)==ESP_ERR_INVALID_STATE&&!out.text);
    seed();r=request();r.validate=NULL;
    uint32_t old=token;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK&&token>old);
    assert(eg_keyboard_clear(&keyboard,old)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_clear(&keyboard,token)==ESP_OK);view("",0);
    assert(eg_keyboard_confirm(&keyboard,token)==ESP_ERR_INVALID_ARG);
    assert(eg_keyboard_backspace(&keyboard,token)==ESP_OK);
    assert(eg_keyboard_delete(&keyboard,token)==ESP_OK);
    for(unsigned i=0;i<7;i++)assert(eg_keyboard_insert(&keyboard,token,'7')==ESP_OK);
    assert(eg_keyboard_insert(&keyboard,token,'8')==ESP_ERR_NO_MEM);view("7777777",7);
    assert(eg_keyboard_cancel(&keyboard,token)==ESP_OK&&strcmp(result,"abc")==0);wiped();
    seed();r=request();r.allow_empty=true;r.initial=NULL;r.initial_length=0;r.validate=NULL;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    assert(eg_keyboard_confirm(&keyboard,token)==ESP_OK&&result[0]==0);wiped();
    seed();r=request();
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_UI,false));
    assert(eg_keyboard_insert(&keyboard,token,'x')==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_shutdown(&keyboard)==ESP_OK&&strcmp(result,"abc")==0);wiped();
    assert(!(caps.ready&EG_CAP_KEYBOARD));old=token;
    assert(eg_capabilities_set_ready(&caps,EG_CAP_UI,true));
    assert(eg_keyboard_init(&keyboard,&caps,&events)==ESP_OK);
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_OK&&token>old);
    assert(eg_keyboard_cancel(&keyboard,old)==ESP_ERR_INVALID_STATE);
    assert(eg_keyboard_cancel(&keyboard,token)==ESP_OK);
    test_modes();
    keyboard.serial=UINT32_MAX;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_ERR_INVALID_STATE&&token==0);
    assert(eg_keyboard_shutdown(&keyboard)==ESP_OK);
    return 0;
}
