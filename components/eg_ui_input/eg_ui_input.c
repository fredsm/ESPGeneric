#include "eg_ui_input.h"
#ifdef EG_LIMIT_INPUT_MAX
#include "eg_workload.h"
#endif

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ui_input_t)<=48, "UI input router must remain compact");
#endif

enum { KEY_NONE, KEY_SELECT, KEY_BACK, KEY_HOME, KEY_PREVIOUS, KEY_NEXT };
enum { TOUCH_IDLE, TOUCH_DOWN, TOUCH_UP };
static const eg_ui_keymap_t defaults={1,2,3,4,5};

static uint16_t code(const eg_ui_keymap_t *k,uint8_t key)
{
    switch(key) {
    case KEY_SELECT:return k->select;
    case KEY_BACK:return k->back;
    case KEY_HOME:return k->home;
    case KEY_PREVIOUS:return k->previous;
    case KEY_NEXT:return k->next;
    default:return 0;
    }
}

static bool valid_map(const eg_ui_keymap_t *k)
{
    for (uint8_t i=KEY_SELECT;i<=KEY_NEXT;++i) {
        uint16_t c=code(k,i);
        if (c>INT16_MAX) return false;
        for (uint8_t j=KEY_SELECT;c && j<i;++j) if (c==code(k,j)) return false;
    }
    return true;
}

static bool owner_dependencies(const eg_ui_input_t *r)
{
    if (!r || !r->initialized || (r->input->events && r->input->events->dispatching))
        return false;
    if (!r->ui->initialized) return true; /* local cleanup after dependency lost */
    return !r->ui->tools->busy && !r->ui->display->busy &&
        !(r->ui->display->events && r->ui->display->events->dispatching) &&
        !(r->ui->tools->binding && r->ui->tools->binding->events &&
          r->ui->tools->binding->events->dispatching);
}

static bool owner_guard(const eg_ui_input_t *r)
{ return r && !r->busy && owner_dependencies(r); }

static bool mutable(const eg_ui_input_t *r)
{
    return owner_guard(r) && eg_input_writable(r->input) && r->ui->initialized &&
        r->ui->tools->initialized && !r->ui->tools->closing && r->ui->tools->binding;
}

static bool visible(const eg_ui_input_t *r,eg_ui_status_t *s)
{
    return !eg_ui_status(r->ui,s) && s->available && s->display_active;
}

static void clear_edges(eg_ui_input_t *r)
{
    r->phase=TOUCH_IDLE;r->origin=EG_UI_FOCUS_NONE;
    for (unsigned i=0;i<3;++i) r->pressed[i]=0;
}

static void sync(eg_ui_input_t *r,const eg_ui_status_t *s)
{
    clear_edges(r);r->revision=s->revision;
    r->focus=!s->current && eg_ui_item(r->ui,0) ? 0 : EG_UI_FOCUS_NONE;
}

#ifdef EG_UI_INPUT_MODAL
static uint8_t modal_count(const eg_ui_input_t *r)
{ return r->modal?r->modal->ops->count(r->modal->context):0; }
static void modal_boundary(eg_ui_input_t *r)
{
    clear_edges(r);r->stale=r->input->count;
    r->focus=r->modal&&(r->modal->methods&EG_UI_MODAL_PHYSICAL)?0:EG_UI_FOCUS_NONE;
}
static esp_err_t modal_close(eg_ui_input_t *r)
{
    if(!r->modal)return ESP_OK;
    uint8_t previous=r->modal->parent_focus;
    esp_err_t err=r->modal->ops->close(r->modal->context);
    if(err)return err;
    r->modal=NULL;modal_boundary(r);
    eg_ui_status_t s;
    if(visible(r,&s)&&s.revision==r->revision)r->focus=previous;
    return ESP_OK;
}
static bool modal_owner(const eg_ui_input_t *r)
{ return owner_dependencies(r)&&(!r->busy||r->in_view); }
bool eg_ui_input_modal_ready(const eg_ui_input_t *r)
{
    eg_ui_status_t s;
    return modal_owner(r)&&r->active&&!r->modal&&eg_input_writable(r->input)&&
        visible(r,&s)&&s.revision==r->revision;
}
esp_err_t eg_ui_input_modal_attach(eg_ui_input_t *r,eg_ui_input_modal_t *m)
{
    if(!m||!m->ops||!m->ops->count||!m->ops->hit||!m->ops->activate||!m->ops->close||
        !m->methods||(m->methods&~(EG_UI_MODAL_TOUCH|EG_UI_MODAL_PHYSICAL)))return ESP_ERR_INVALID_ARG;
    if(!eg_ui_input_modal_ready(r)||!m->ops->count(m->context))return ESP_ERR_INVALID_STATE;
    m->parent_focus=r->focus;r->modal=m;modal_boundary(r);return ESP_OK;
}
esp_err_t eg_ui_input_modal_close(eg_ui_input_t *r,eg_ui_input_modal_t *m)
{
    if(!m)return ESP_ERR_INVALID_ARG;
    if(!owner_guard(r)||r->modal!=m)return ESP_ERR_INVALID_STATE;
    return modal_close(r);
}
esp_err_t eg_ui_input_modal_refresh(eg_ui_input_t *r,eg_ui_input_modal_t *m)
{
    eg_ui_status_t s;
    if(!m)return ESP_ERR_INVALID_ARG;
    if(!mutable(r)||!r->active||r->modal!=m||!visible(r,&s)||s.revision!=r->revision||!modal_count(r))
        return ESP_ERR_INVALID_STATE;
    modal_boundary(r);return ESP_OK;
}
uint8_t eg_ui_input_modal_focus(const eg_ui_input_t *r,const eg_ui_input_modal_t *m)
{
    eg_ui_status_t s;
    if(!r||!m||!r->active||r->modal!=m||!eg_input_writable(r->input)||!visible(r,&s)||
        s.revision!=r->revision||r->focus>=modal_count(r))return EG_UI_FOCUS_NONE;
    return r->focus;
}
static esp_err_t modal_activate(eg_ui_input_t *r,uint8_t index)
{
    if(index>=modal_count(r))return ESP_OK;
    clear_edges(r);
    bool changed=false;
    esp_err_t err=r->modal->ops->activate(r->modal->context,index,&changed);
    if(!modal_count(r)){
        esp_err_t close=modal_close(r);
        return err?err:close;
    }
    if(changed)modal_boundary(r);
    return err;
}
static esp_err_t modal_move(eg_ui_input_t *r,int16_t delta)
{
    uint8_t count=modal_count(r);
    if(!count||!(r->modal->methods&EG_UI_MODAL_PHYSICAL))return ESP_OK;
    int32_t index=(r->focus<count?r->focus:0)+(int32_t)delta;
    index%=count;if(index<0)index+=count;
    clear_edges(r);r->focus=(uint8_t)index;return ESP_OK;
}
#endif

esp_err_t eg_ui_input_init(eg_ui_input_t *r,eg_ui_t *ui,eg_input_t *input,
                           const eg_ui_keymap_t *keys,eg_ui_view_input_t view,void *context)
{
    if (!r || !ui || !input) return ESP_ERR_INVALID_ARG;
    if (!keys) keys=&defaults;
    if (!valid_map(keys)) return ESP_ERR_INVALID_ARG;
    eg_ui_status_t s;
    if (r->initialized || !eg_input_writable(input) || eg_ui_status(ui,&s) ||
        input->caps!=ui->tools->capabilities || ui->tools->busy || ui->display->busy ||
        (ui->display->events && ui->display->events->dispatching) ||
        (ui->tools->binding->events && ui->tools->binding->events->dispatching))
        return ESP_ERR_INVALID_STATE;
    *r=(eg_ui_input_t){.ui=ui,.input=input,.keys=keys,.view=view,.context=context,
        .focus=EG_UI_FOCUS_NONE,.origin=EG_UI_FOCUS_NONE,.initialized=true};
    return ESP_OK;
}

esp_err_t eg_ui_input_start(eg_ui_input_t *r)
{
    eg_ui_status_t s;
    if (!mutable(r) || r->active || r->input->count || !visible(r,&s)) return ESP_ERR_INVALID_STATE;
    sync(r,&s);r->stale=0;r->active=true;
    return ESP_OK;
}

static esp_err_t deactivate(eg_ui_input_t *r)
{
#ifdef EG_UI_INPUT_MODAL
    esp_err_t err=modal_close(r);if(err)return err;
#endif
    r->active=false;r->stale=0;r->focus=EG_UI_FOCUS_NONE;clear_edges(r);
    return ESP_OK;
}

esp_err_t eg_ui_input_stop(eg_ui_input_t *r)
{
    if (!owner_guard(r)) return ESP_ERR_INVALID_STATE;
    return deactivate(r);
}

esp_err_t eg_ui_input_shutdown(eg_ui_input_t *r)
{
    if (!r) return ESP_ERR_INVALID_ARG;
    if (!r->initialized) return ESP_OK;
    if (!owner_guard(r)) return ESP_ERR_INVALID_STATE;
#ifdef EG_UI_INPUT_MODAL
    esp_err_t err=modal_close(r);if(err)return err;
#endif
    *r=(eg_ui_input_t){0};
    return ESP_OK;
}

static unsigned cells(const eg_ui_status_t *s) { return (unsigned)s->grid.columns*s->grid.rows; }

static esp_err_t move(eg_ui_input_t *r,const eg_ui_status_t *s,int16_t delta)
{
    size_t count=eg_tools_count(r->ui->tools);
    if (!count) return ESP_OK;
    int32_t index=(int32_t)(s->page*cells(s)+(r->focus==EG_UI_FOCUS_NONE ? 0 : r->focus))+delta;
    if (index<0) index=0;
    if ((size_t)index>=count) index=(int32_t)count-1;
    uint8_t page=(uint8_t)((unsigned)index/cells(s));
    esp_err_t err=eg_ui_set_page(r->ui,page);
    if (!err) {
        clear_edges(r);r->revision=r->ui->revision;
        r->focus=(uint8_t)((unsigned)index%cells(s));
    }
    return err;
}

static esp_err_t page_move(eg_ui_input_t *r,const eg_ui_status_t *s,int direction)
{
    int page=(int)s->page+direction;
    if (page<0 || page>=s->pages) return ESP_OK;
    return eg_ui_set_page(r->ui,(uint8_t)page);
}

static esp_err_t forward(eg_ui_input_t *r,const eg_ui_status_t *s,const eg_input_event_t *e)
{
#ifdef EG_UI_INPUT_MODAL
    if(!s->current||!r->view)return ESP_OK;
    r->in_view=true;esp_err_t err=r->view(r->context,s->current,e);r->in_view=false;return err;
#else
    return s->current && r->view ? r->view(r->context,s->current,e) : ESP_OK;
#endif
}

static esp_err_t keys(eg_ui_input_t *r,const eg_ui_status_t *s,const eg_input_event_t *e)
{
    uint8_t key=KEY_NONE;
    for (uint8_t i=KEY_SELECT;i<=KEY_NEXT;++i) {
        if ((uint16_t)e->value==code(r->keys,i)) { key=i;break; }
    }
#ifdef EG_UI_INPUT_MODAL
    if(r->modal&&(!key||(!(r->modal->methods&EG_UI_MODAL_PHYSICAL)&&key!=KEY_BACK&&key!=KEY_HOME)))return ESP_OK;
#endif
    if (!key) return forward(r,s,e);
    unsigned source=e->source==EG_INPUT_BUTTON?0:e->source==EG_INPUT_ENCODER?1:2;
    uint8_t bit=(uint8_t)(1u<<key);
    if (e->kind==EG_INPUT_PRESS) { r->pressed[source]|=bit;return ESP_OK; }
    if (!(r->pressed[source]&bit)) return ESP_OK;
    if (e->kind!=EG_INPUT_RELEASE && e->kind!=EG_INPUT_LONG_PRESS) return ESP_OK;
    r->pressed[source]&=(uint8_t)~bit; /* long consumes short release */
#ifdef EG_UI_INPUT_MODAL
    if(r->modal){
        if(key==KEY_BACK||key==KEY_HOME)return modal_close(r);
        if(e->kind==EG_INPUT_LONG_PRESS)return ESP_OK;
        if(key==KEY_PREVIOUS||key==KEY_NEXT)return modal_move(r,key==KEY_PREVIOUS?-1:1);
        return modal_activate(r,r->focus);
    }
#endif
    if (key==KEY_BACK || key==KEY_HOME) {
        clear_edges(r);
        return key==KEY_HOME || e->kind==EG_INPUT_LONG_PRESS ? eg_ui_home(r->ui) : eg_ui_back(r->ui);
    }
    if (e->kind==EG_INPUT_LONG_PRESS) return forward(r,s,e);
    if (s->current) return forward(r,s,e);
    if (key==KEY_PREVIOUS || key==KEY_NEXT) return move(r,s,key==KEY_PREVIOUS?-1:1);
    const eg_tool_descriptor_t *d=eg_ui_item(r->ui,r->focus);
    return d ? eg_ui_open(r->ui,d->id) : ESP_OK;
}

static bool touch_event(uint8_t kind)
{
    return (kind>=EG_INPUT_TOUCH_DOWN && kind<=EG_INPUT_TOUCH_UP) ||
           (kind>=EG_INPUT_TOUCH_CANCEL && kind<=EG_INPUT_SWIPE_DOWN);
}

static esp_err_t touch(eg_ui_input_t *r,const eg_ui_status_t *s,const eg_input_event_t *e)
{
#ifdef EG_UI_INPUT_MODAL
    if(r->modal&&!(r->modal->methods&EG_UI_MODAL_TOUCH))return ESP_OK;
#endif
    /* Only a matching UP + classified gesture can act, and only if no
     * navigation or focus change occurred since its DOWN. */
    if (e->kind==EG_INPUT_TOUCH_DOWN) {
        if (r->phase==TOUCH_DOWN) { r->phase=TOUCH_IDLE;return ESP_OK; }
        r->phase=TOUCH_DOWN;r->touch_source=e->source;r->origin=EG_UI_FOCUS_NONE;
#ifdef EG_UI_INPUT_MODAL
        if(r->modal){
            uint8_t index;
            if(r->modal->ops->hit(r->modal->context,e->x,e->y,&index))r->origin=index;
        }else
#endif
        if (!s->current) {
            uint8_t cell;
            if (eg_ui_grid_hit(&s->grid,e->x,e->y,&cell) && eg_ui_item(r->ui,cell)) r->origin=cell;
        }
        if (e->x>=s->grid.width || e->y>=s->grid.height) r->phase=TOUCH_IDLE;
        return ESP_OK;
    }
    if (r->touch_source!=e->source || e->x>=s->grid.width || e->y>=s->grid.height) {
        r->phase=TOUCH_IDLE;return ESP_OK;
    }
    if (e->kind==EG_INPUT_TOUCH_CANCEL) { r->phase=TOUCH_IDLE;return ESP_OK; }
    if (e->kind==EG_INPUT_TOUCH_MOVE) {
        if(r->phase!=TOUCH_DOWN)r->phase=TOUCH_IDLE;
#ifdef EG_UI_INPUT_MODAL
        if(r->modal&&r->phase==TOUCH_DOWN){
            uint8_t index;
            if(!r->modal->ops->hit(r->modal->context,e->x,e->y,&index)||index!=r->origin)r->phase=TOUCH_IDLE;
        }
#endif
        return ESP_OK;
    }
    if (e->kind==EG_INPUT_TOUCH_UP) {
        if (r->phase==TOUCH_DOWN) { r->phase=TOUCH_UP;r->up_x=e->x;r->up_y=e->y; }
        else r->phase=TOUCH_IDLE;
        return ESP_OK;
    }
    bool matched=r->phase==TOUCH_UP && r->up_x==e->x && r->up_y==e->y;
    r->phase=TOUCH_IDLE;
    if (!matched) return ESP_OK;
#ifdef EG_UI_INPUT_MODAL
    if(r->modal){
        uint8_t index;
        if(e->kind==EG_INPUT_TAP&&r->modal->ops->hit(r->modal->context,e->x,e->y,&index)&&index==r->origin){
            if(r->modal->methods&EG_UI_MODAL_PHYSICAL)r->focus=index;
            return modal_activate(r,index);
        }
        return ESP_OK; /* global swipes and all unclaimed events stay modal */
    }
#endif
    if (e->kind==EG_INPUT_SWIPE_UP) { clear_edges(r);return eg_ui_home(r->ui); }
    if (s->current) return forward(r,s,e);
    if (e->kind==EG_INPUT_SWIPE_LEFT || e->kind==EG_INPUT_SWIPE_RIGHT)
        return page_move(r,s,e->kind==EG_INPUT_SWIPE_LEFT?1:-1);
    if (e->kind==EG_INPUT_TAP) {
        uint8_t cell;
        if (eg_ui_grid_hit(&s->grid,e->x,e->y,&cell) && cell==r->origin) {
            const eg_tool_descriptor_t *d=eg_ui_item(r->ui,cell);
            if (d) return eg_ui_open(r->ui,d->id);
        }
    }
    return ESP_OK;
}

static esp_err_t route(eg_ui_input_t *r,const eg_ui_status_t *s,const eg_input_event_t *e)
{
#ifdef EG_UI_INPUT_MODAL
    if (r->shell && r->view && !r->modal) {
        r->in_view=true;
        esp_err_t result=r->view(r->context,s->current,e);
        r->in_view=false;
        return result;
    }
#endif
    if (touch_event(e->kind)) return touch(r,s,e);
    if (r->phase==TOUCH_UP) r->phase=TOUCH_IDLE; /* no gesture after intervening event */
#ifdef EG_UI_INPUT_MODAL
    if(r->modal&&e->kind==EG_INPUT_ROTATE)return modal_move(r,e->value);
#endif
    if (e->kind==EG_INPUT_ROTATE)
        return s->current ? forward(r,s,e) : move(r,s,e->value);
    return keys(r,s,e);
}

esp_err_t eg_ui_input_pump(eg_ui_input_t *r,uint8_t budget,uint8_t *processed)
{
    if (!processed) return ESP_ERR_INVALID_ARG;
    *processed=0;
    if (!mutable(r) || !r->active) {
#ifdef EG_UI_INPUT_MODAL
        if(owner_guard(r)&&r->modal){esp_err_t err=deactivate(r);if(err)return err;}
#endif
        return ESP_ERR_INVALID_STATE;
    }
    eg_ui_status_t s;
    if (!visible(r,&s)) { esp_err_t err=deactivate(r);return err?err:ESP_ERR_INVALID_STATE; }
#ifdef EG_UI_INPUT_MODAL
    if(r->modal&&(s.revision!=r->revision||!modal_count(r))){
        esp_err_t err=modal_close(r);if(err)return err;
    }
#endif
    if (s.revision!=r->revision) { sync(r,&s);r->stale=r->input->count; }
    uint8_t limit=budget<r->input->count?budget:r->input->count;
    if (limit>EG_INPUT_CAPACITY) limit=EG_INPUT_CAPACITY;
#ifdef EG_LIMIT_INPUT_MAX
    unsigned batch=EG_WORK_ALLOWANCE(INPUT,EG_INPUT_CAPACITY,EG_RESOURCE_COUNT,eg_work_pressure());
    if (limit>batch) limit=(uint8_t)batch;
#endif
    r->busy=true;
    esp_err_t err=ESP_OK;
    while (*processed<limit) {
        eg_input_event_t event;
        err=eg_input_take(r->input,&event);
        if (err) break;
        ++*processed;
        if (r->stale) { --r->stale;continue; }
        err=route(r,&s,&event);
        if (!eg_input_writable(r->input) || !visible(r,&s)) {
            esp_err_t stop=deactivate(r);if(!err)err=stop?stop:ESP_ERR_INVALID_STATE;break;
        }
#ifdef EG_UI_INPUT_MODAL
        if(r->modal&&(s.revision!=r->revision||!modal_count(r))){
            esp_err_t close=modal_close(r);if(!err)err=close;if(close)break;
        }
#endif
        if (s.revision!=r->revision) { sync(r,&s);r->stale=r->input->count; }
        if (err) break;
    }
    r->busy=false;
    return err;
}

uint8_t eg_ui_input_focus(const eg_ui_input_t *r)
{
    eg_ui_status_t s;
    if (!r || !r->initialized || !r->active || !r->input->running || !visible(r,&s) || s.current) return EG_UI_FOCUS_NONE;
#ifdef EG_UI_INPUT_MODAL
    if(r->modal)return EG_UI_FOCUS_NONE;
#endif
    if (s.revision!=r->revision) return eg_ui_item(r->ui,0)?0:EG_UI_FOCUS_NONE;
    return r->focus;
}
