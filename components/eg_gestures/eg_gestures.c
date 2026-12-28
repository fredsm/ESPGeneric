#include "eg_gestures.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_gestures_t)<=40,"gesture context budget");
#endif
static bool ready(const eg_gestures_t *m)
{
    return m && m->initialized && eg_input_writable(m->input);
}
esp_err_t eg_gestures_init(eg_gestures_t *m,eg_input_t *input,eg_touch_t *touch)
{
    if(!m || !touch)return ESP_ERR_INVALID_ARG;
    if(m->initialized || !eg_input_writable(input) || !touch->initialized)return ESP_ERR_INVALID_STATE;
    *m=(eg_gestures_t){.input=input,.touch=touch,.initialized=true};
    return ESP_OK;
}
static esp_err_t flush(eg_gestures_t *m)
{
    if(!m->pending.kind)return ESP_OK;
    esp_err_t e;
    if(m->gesture){
        eg_input_event_t gesture=m->pending;gesture.kind=m->gesture;
        e=eg_input_submit_pair(m->input,&m->pending,&gesture);
    }else e=eg_input_submit(m->input,&m->pending);
    if(!e){m->pending.kind=0;m->gesture=0;}
    else if(e==ESP_ERR_NO_MEM && m->contact)m->ambiguous=true;
    return e;
}
static void event(eg_gestures_t *m,uint8_t kind)
{
    m->pending=(eg_input_event_t){.x=m->x,.y=m->y,.kind=kind,.source=EG_INPUT_TOUCH};
}
static uint16_t distance(uint16_t a,uint16_t b){return a>b?a-b:b-a;}
static uint16_t maximum(uint16_t a,uint16_t b){return a>b?a:b;}
static uint8_t classify(const eg_gestures_t *m,const eg_touch_status_t *s)
{
    if(m->ambiguous)return 0;
    unsigned short_side=s->width<s->height?s->width:s->height;
    unsigned slop=maximum(2,(uint16_t)(short_side/32u));
    unsigned swipe=maximum(4,(uint16_t)(short_side/8u));
    uint32_t elapsed=m->held_ms;
    unsigned dx=distance(m->x,m->start_x),dy=distance(m->y,m->start_y);
    if(m->excursion<=slop){
        if(elapsed<=250u)return EG_INPUT_TAP;
        if(elapsed>=600u)return EG_INPUT_TOUCH_HOLD;
        return 0;
    }
    if(elapsed<=1000u){
        if(dx>=swipe && dx>=dy*2u)return m->x>m->start_x?EG_INPUT_SWIPE_RIGHT:EG_INPUT_SWIPE_LEFT;
        if(dy>=swipe && dy>=dx*2u)return m->y>m->start_y?EG_INPUT_SWIPE_DOWN:EG_INPUT_SWIPE_UP;
    }
    return 0;
}
esp_err_t eg_gestures_cancel(eg_gestures_t *m)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    esp_err_t e=flush(m);if(e)return e;
    if(m->contact){m->contact=false;event(m,EG_INPUT_TOUCH_CANCEL);}
    e=flush(m);
    if(!e)m->clock_valid=false; /* explicit cancellation ends the sampling epoch */
    return e;
}
esp_err_t eg_gestures_poll(eg_gestures_t *m,uint32_t now)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    uint32_t delta=m->clock_valid?now-m->last_ms:0;
    if(delta>INT32_MAX)return ESP_ERR_INVALID_ARG;
    if(m->contact && delta>250u)m->ambiguous=true;
    if(m->contact && m->held_ms<1001u){
        uint32_t left=1001u-m->held_ms;
        m->held_ms+=delta>left?left:delta;
    }
    m->clock_valid=true;m->last_ms=now;
    esp_err_t e=flush(m);if(e)return e;
    /* A stopped/faulted touch provider invalidates an active gesture. */
    e=eg_touch_poll(m->touch);
    eg_touch_status_t s;
    if(e || eg_touch_status(m->touch,&s) || !s.valid){
        esp_err_t cancel=eg_gestures_cancel(m);
        return cancel?cancel:(e?e:ESP_ERR_INVALID_STATE);
    }
    if(s.sample.pressed){
        uint16_t x=s.sample.x,y=s.sample.y;
        if(!m->contact){
            m->contact=true;m->x=m->start_x=x;m->y=m->start_y=y;
            m->held_ms=0;m->excursion=0;m->ambiguous=false;event(m,EG_INPUT_TOUCH_DOWN);
        }else if(x!=m->x || y!=m->y){
            m->x=x;m->y=y;
            m->excursion=maximum(m->excursion,maximum(distance(x,m->start_x),distance(y,m->start_y)));
            event(m,EG_INPUT_TOUCH_MOVE);
        }
    }else if(m->contact){
        m->contact=false;
        event(m,EG_INPUT_TOUCH_UP);
        m->gesture=classify(m,&s);
    }
    return flush(m);
}
esp_err_t eg_gestures_shutdown(eg_gestures_t *m)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    m->pending.kind=0;m->gesture=0;m->contact=false;m->clock_valid=false;
    return ESP_OK;
}
