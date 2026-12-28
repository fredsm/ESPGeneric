#include "eg_input.h"

_Static_assert(sizeof(eg_input_event_t)==8, "input event must remain compact");
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_input_t)<=80, "input context must remain compact");
#endif

static bool mutable(const eg_input_t *m)
{
    return eg_input_writable(m);
}

esp_err_t eg_input_init(eg_input_t *m, eg_capabilities_t *caps, eg_event_bus_t *events)
{
    if (!m || !caps) return ESP_ERR_INVALID_ARG;
    if (m->initialized || (events && events->dispatching) ||
        !(caps->compiled&EG_CAP_INPUT) || (caps->ready&EG_CAP_INPUT))
        return ESP_ERR_INVALID_STATE;
    *m=(eg_input_t){.caps=caps,.events=events,.initialized=true,.running=true};
    (void)eg_capabilities_set_ready(caps,EG_CAP_INPUT,true);
    return ESP_OK;
}

static bool valid(const eg_input_event_t *e)
{
    if (!e || e->source<EG_INPUT_BUTTON || e->source>EG_INPUT_VIRTUAL) return false;
    if ((e->kind>=EG_INPUT_TOUCH_DOWN && e->kind<=EG_INPUT_TOUCH_UP) ||
        (e->kind>=EG_INPUT_TOUCH_CANCEL && e->kind<=EG_INPUT_SWIPE_DOWN))
        return (e->source==EG_INPUT_TOUCH || e->source==EG_INPUT_VIRTUAL) && !e->value;
    if (e->x || e->y || e->source==EG_INPUT_TOUCH) return false;
    if (e->kind==EG_INPUT_PRESS || e->kind==EG_INPUT_RELEASE) return e->value>0;
    if (e->kind==EG_INPUT_LONG_PRESS)
        return (e->source==EG_INPUT_BUTTON || e->source==EG_INPUT_VIRTUAL) && e->value>0;
    return e->kind==EG_INPUT_ROTATE && (e->source==EG_INPUT_ENCODER || e->source==EG_INPUT_VIRTUAL) && e->value!=0;
}

esp_err_t eg_input_submit(eg_input_t *m, const eg_input_event_t *e)
{
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!valid(e)) return ESP_ERR_INVALID_ARG;
    if (m->count && e->kind==EG_INPUT_TOUCH_MOVE) {
        eg_input_event_t *last=&m->queue[(m->head+m->count-1u)%EG_INPUT_CAPACITY];
        if (last->kind==e->kind && last->source==e->source) { *last=*e; return ESP_OK; }
    }
    if (m->count==EG_INPUT_CAPACITY) {
        if (m->rejected<UINT16_MAX) ++m->rejected;
        return ESP_ERR_NO_MEM;
    }
    m->queue[(m->head+m->count)%EG_INPUT_CAPACITY]=*e;
    ++m->count;
    return ESP_OK;
}

esp_err_t eg_input_submit_pair(eg_input_t *m,const eg_input_event_t *a,const eg_input_event_t *b)
{
    if(!mutable(m))return ESP_ERR_INVALID_STATE;
    if(!valid(a) || !valid(b) || a->kind==EG_INPUT_TOUCH_MOVE || b->kind==EG_INPUT_TOUCH_MOVE)
        return ESP_ERR_INVALID_ARG;
    if(m->count>EG_INPUT_CAPACITY-2u){
        if(m->rejected<UINT16_MAX)++m->rejected;
        return ESP_ERR_NO_MEM;
    }
    /* Copy first, even if the caller points at queue storage. */
    eg_input_event_t first=*a,second=*b;
    (void)eg_input_submit(m,&first);
    (void)eg_input_submit(m,&second);
    return ESP_OK;
}

esp_err_t eg_input_take(eg_input_t *m, eg_input_event_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    if (!mutable(m)) return ESP_ERR_INVALID_STATE;
    if (!m->count) return ESP_ERR_NOT_FOUND;
    *out=m->queue[m->head];
    m->head=(m->head+1u)%EG_INPUT_CAPACITY;
    --m->count;
    return ESP_OK;
}

esp_err_t eg_input_status(const eg_input_t *m, eg_input_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(eg_input_status_t){0};
    if (!m || !m->initialized) return ESP_ERR_INVALID_STATE;
    *out=(eg_input_status_t){.rejected=m->rejected,.pending=m->count,.running=m->running};
    return ESP_OK;
}

esp_err_t eg_input_shutdown(eg_input_t *m)
{
    if (!m || !m->initialized || (m->events && m->events->dispatching)) return ESP_ERR_INVALID_STATE;
    if (!m->running) return ESP_OK;
    m->running=false; m->count=0; m->head=0;
    (void)eg_capabilities_set_ready(m->caps,EG_CAP_INPUT,false);
    return ESP_OK;
}
