#include "eg_keyboard_modal.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_keyboard_modal_t)<=52,"caller-owned modal must remain compact");
#endif
_Static_assert((unsigned)EG_KEYBOARD_TOUCH==(unsigned)EG_UI_MODAL_TOUCH &&
    (unsigned)EG_KEYBOARD_PHYSICAL==(unsigned)EG_UI_MODAL_PHYSICAL,"input method agreement");

static bool owns(const eg_keyboard_modal_t *m)
{
    return m&&m->result==EG_KEYBOARD_MODAL_ACTIVE&&m->keyboard&&
        eg_keyboard_active(m->keyboard)&&m->token&&m->token==m->keyboard->serial;
}
static bool mode(const eg_keyboard_modal_t *m,eg_keyboard_mode_view_t *v)
{ return owns(m)&&!eg_keyboard_mode_view(m->keyboard,m->token,&m->layout,v); }
static void cache_page(eg_keyboard_modal_t *m,const eg_keyboard_mode_view_t *v)
{
    m->mode=v->mode;m->page=v->page;m->uppercase=v->uppercase;
    m->count=eg_keyboard_mode_page_count(&m->layout,(eg_keyboard_mode_t)v->mode,v->page);
}
static uint8_t count(void *context)
{
    eg_keyboard_modal_t *m=context;eg_keyboard_view_t v;
    /* Cheap readiness/token guard per raw input edge; only recompute
     * page metadata at open, activation or relayout. */
    return owns(m)&&!eg_keyboard_view(m->keyboard,m->token,&v)?m->count:0;
}
static bool hit(void *context,uint16_t x,uint16_t y,uint8_t *index)
{
    eg_keyboard_modal_t *m=context;
    return count(m)&&eg_keyboard_mode_page_hit(&m->layout,(eg_keyboard_mode_t)m->mode,m->page,x,y,index);
}
static esp_err_t close_adapter(void *context)
{
    eg_keyboard_modal_t *m=context;
    if(owns(m)){
        esp_err_t err=eg_keyboard_cancel(m->keyboard,m->token);
        if(err)return err;
    }
    if(m->result==EG_KEYBOARD_MODAL_ACTIVE)m->result=EG_KEYBOARD_MODAL_CANCELLED;
    m->token=0;m->router=NULL;m->keyboard=NULL;m->count=0;
    return ESP_OK;
}
static esp_err_t activate(void *context,uint8_t index,bool *changed)
{
    eg_keyboard_modal_t *m=context;eg_keyboard_mode_view_t after;
    eg_keyboard_key_t key;
    *changed=false;
    if(!count(m)||!eg_keyboard_mode_page_at(&m->layout,(eg_keyboard_mode_t)m->mode,m->page,index,&key))
        return ESP_ERR_INVALID_STATE;
    esp_err_t err=eg_keyboard_activate(m->keyboard,m->token,&m->layout,index);
    m->last_error=err;++m->revision;
    if(!err&&!eg_keyboard_active(m->keyboard)){
        m->result=key.action==EG_KEYBOARD_KEY_ENTER?EG_KEYBOARD_MODAL_CONFIRMED:EG_KEYBOARD_MODAL_CANCELLED;
        *changed=true;
    }else if(mode(m,&after)){
        *changed=m->mode!=after.mode||m->page!=after.page||m->uppercase!=after.uppercase;
        cache_page(m,&after);
        if(*changed&&m->present_methods)m->binding.methods=0; /* wait for new page paint */
    }else m->count=0;
    /* Full input, rejected validation and empty required text are
     * recoverable. Report via last_error, not a fatal UI pump failure.
     * If readiness was lost, count=0 triggers safe cancellation. */
    return ESP_OK;
}
static const eg_ui_input_modal_ops_t ops={.count=count,.hit=hit,.activate=activate,.close=close_adapter};

static esp_err_t geometry(const eg_ui_input_t *r,const eg_keyboard_layout_request_t *q,eg_keyboard_layout_t *l)
{
    if(!q)return ESP_ERR_INVALID_ARG;
    eg_ui_status_t s;
    if(!r||!r->ui||eg_ui_status(r->ui,&s)||!s.available||!s.display_active)return ESP_ERR_INVALID_STATE;
    if((uint32_t)q->viewport.x+q->viewport.width>s.grid.width||
        (uint32_t)q->viewport.y+q->viewport.height>s.grid.height)return ESP_ERR_INVALID_ARG;
    return eg_keyboard_layout_select(q,l);
}
esp_err_t eg_keyboard_modal_open(eg_keyboard_modal_t *m,eg_keyboard_t *k,eg_ui_input_t *r,
    const eg_keyboard_request_t *request,const eg_keyboard_layout_request_t *q)
{
    if(!m||!k||!r||!request||!q)return ESP_ERR_INVALID_ARG;
    if(m->result==EG_KEYBOARD_MODAL_ACTIVE||eg_keyboard_active(k)||!eg_ui_input_modal_ready(r)||
        k->caps!=r->input->caps)return ESP_ERR_INVALID_STATE;
    eg_keyboard_layout_t l;esp_err_t err=geometry(r,q,&l);if(err)return err;
    if(request->initial_mode>EG_KEYBOARD_MODE_DIGITS_ONLY)return ESP_ERR_INVALID_ARG;
    if(!eg_keyboard_mode_pages(&l,(eg_keyboard_mode_t)request->initial_mode,NULL))return ESP_ERR_NOT_SUPPORTED;
    uint32_t token;
    err=eg_keyboard_open(k,request,&token);if(err)return err;
    *m=(eg_keyboard_modal_t){.binding={.ops=&ops,.context=m,.methods=q->input_methods},
        .router=r,.keyboard=k,.layout=l,.token=token,.result=EG_KEYBOARD_MODAL_ACTIVE};
    eg_keyboard_mode_view_t v;
    if(!mode(m,&v)){(void)close_adapter(m);return ESP_ERR_INVALID_STATE;}
    cache_page(m,&v);
    err=eg_ui_input_modal_attach(r,&m->binding);
    /* Same owner task; no work or user callback between preflight and
     * attachment. Fail closed if the dependency invariant ever changes. */
    if(err)(void)close_adapter(m);
    return err;
}
esp_err_t eg_keyboard_modal_close(eg_keyboard_modal_t *m)
{
    if(!m)return ESP_ERR_INVALID_ARG;
    if(m->result!=EG_KEYBOARD_MODAL_ACTIVE)return ESP_OK;
    if(!m->router)return ESP_ERR_INVALID_STATE;
    return eg_ui_input_modal_close(m->router,&m->binding);
}
esp_err_t eg_keyboard_modal_relayout(eg_keyboard_modal_t *m,const eg_keyboard_layout_request_t *q)
{
    if(!m||!q)return ESP_ERR_INVALID_ARG;
    if(!owns(m)||!m->router)return ESP_ERR_INVALID_STATE;
    if(q->input_methods!=(m->present_methods?m->present_methods:m->binding.methods))return ESP_ERR_INVALID_ARG;
    eg_keyboard_layout_t l;esp_err_t err=geometry(m->router,q,&l);if(err)return err;
    eg_keyboard_mode_view_t v;if(!mode(m,&v))return ESP_ERR_INVALID_STATE;
    if(!eg_keyboard_mode_pages(&l,(eg_keyboard_mode_t)v.mode,NULL))return ESP_ERR_NOT_SUPPORTED;
    err=eg_ui_input_modal_refresh(m->router,&m->binding);if(err)return err;
    err=eg_keyboard_mode_reset_page(m->keyboard,m->token);if(err)return err;
    m->layout=l;
    if(!mode(m,&v)){m->count=0;return ESP_ERR_INVALID_STATE;}
    cache_page(m,&v);++m->revision;
    if(m->present_methods)m->binding.methods=0;
    return ESP_OK;
}
uint8_t eg_keyboard_modal_focus(const eg_keyboard_modal_t *m)
{
    return owns(m)?eg_ui_input_modal_focus(m->router,&m->binding):EG_UI_FOCUS_NONE;
}
