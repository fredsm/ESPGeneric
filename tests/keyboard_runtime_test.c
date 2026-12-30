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
    keyboard.serial=UINT32_MAX;
    assert(eg_keyboard_open(&keyboard,&r,&token)==ESP_ERR_INVALID_STATE&&token==0);
    assert(eg_keyboard_shutdown(&keyboard)==ESP_OK);
    return 0;
}
