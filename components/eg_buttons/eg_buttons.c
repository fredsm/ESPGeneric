#include "eg_buttons.h"
#include <string.h>

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_buttons_t)<=272,"button context budget");
#endif
static bool valid(const eg_board_button_t *b)
{
    if(!b->device || !b->code || b->code>INT16_MAX || b->debounce_ms<5 || b->debounce_ms>100 ||
        (b->hold_ms && (b->hold_ms<300 || b->hold_ms>5000)))return false;
    const eg_board_device_t *d=eg_board_find_device(b->device);
    return d && d->kind==EG_BOARD_GPIO && !d->config.gpio.output && !strcmp(d->driver,"gpio");
}
static bool ready(const eg_buttons_t *m)
{
    return m && m->initialized && eg_input_writable(m->input);
}
esp_err_t eg_buttons_init(eg_buttons_t *m,eg_input_t *input,eg_resources_t *r,uint8_t owner)
{
    if(!m || !r || owner>=EG_RESOURCE_OWNER_LIMIT)return ESP_ERR_INVALID_ARG;
    if(m->initialized || !eg_input_writable(input))return ESP_ERR_INVALID_STATE;
    size_t n=0;const eg_board_button_t *b=eg_board_buttons(&n);
    if(n>EG_BOARD_BUTTON_LIMIT || (n && (!b || !eg_board_info()->routing_verified)))return ESP_ERR_INVALID_ARG;
    for(size_t k=0;k<n;k++){
        if(!valid(&b[k]))return ESP_ERR_INVALID_ARG;
        for(size_t j=0;j<k;j++)
            if(b[j].code==b[k].code || !strcmp(b[j].device,b[k].device))return ESP_ERR_INVALID_ARG;
    }
    *m=(eg_buttons_t){.input=input,.resources=r,.bindings=b,.count=(uint8_t)n,.owner=owner,.initialized=true};
    return ESP_OK;
}
static esp_err_t close_all(eg_buttons_t *m)
{
    esp_err_t first=ESP_OK;
    for(unsigned k=m->count;k>0;k--){
        unsigned i=k-1;uint8_t bit=(uint8_t)(1u<<i);
        if(!(m->attempted&bit))continue;
        esp_err_t e=eg_gpio_close(&m->keys[i].gpio);
        if(e){if(!first)first=e;}
        else m->attempted&=(uint8_t)~bit;
    }
    return first;
}
esp_err_t eg_buttons_start(eg_buttons_t *m)
{
    if(!ready(m) || m->active || m->attempted)return ESP_ERR_INVALID_STATE;
    if(!m->count)return ESP_ERR_NOT_SUPPORTED;
    /* Single owner-task preflight: no configure calls on known collision or
     * insufficient registry capacity. The GPIO wrapper still owns claims. */
    if(m->resources->count+m->count>EG_RESOURCE_LIMIT)return ESP_ERR_INVALID_STATE;
    for(unsigned i=0;i<m->count;i++){
        const eg_board_device_t *d=eg_board_find_device(m->bindings[i].device);
        if(!d || !eg_board_gpio_assignable(d->config.gpio.pin) || d->config.gpio.pin>=64 ||
            !(m->resources->policy.gpio&(UINT64_C(1)<<d->config.gpio.pin)) ||
            eg_resources_owner(m->resources,(eg_resource_key_t){EG_RESOURCE_GPIO,d->config.gpio.pin})!=EG_RESOURCE_NO_OWNER)
            return ESP_ERR_INVALID_STATE;
    }
    for(unsigned i=0;i<m->count;i++){
        eg_button_state_t *s=&m->keys[i];
        /* Successfully stopped handles may be reopened. No active copies. */
        *s=(eg_button_state_t){0};
        m->attempted|=(uint8_t)(1u<<i);
        esp_err_t e=eg_gpio_open(&s->gpio,m->resources,m->owner,m->bindings[i].device);
        if(e){(void)close_all(m);return e;}
    }
    m->active=true;m->clock_valid=false;
    return ESP_OK;
}
static esp_err_t flush(eg_buttons_t *m,unsigned i)
{
    eg_button_state_t *s=&m->keys[i];
    if(!s->pending)return ESP_OK;
    const eg_input_event_t event={.source=EG_INPUT_BUTTON,.kind=s->pending,.value=(int16_t)m->bindings[i].code};
    esp_err_t e=eg_input_submit(m->input,&event);
    if(!e)s->pending=0;
    return e;
}
esp_err_t eg_buttons_poll(eg_buttons_t *m,uint32_t now)
{
    if(!ready(m) || !m->active)return ESP_ERR_INVALID_STATE;
    if(m->clock_valid && now-m->last_ms>INT32_MAX)return ESP_ERR_INVALID_ARG;
    m->last_ms=now;m->clock_valid=true;
    /* Flush blocked edge before sampling any other input. */
    for(unsigned i=0;i<m->count;i++){esp_err_t e=flush(m,i);if(e)return e;}
    for(unsigned i=0;i<m->count;i++){
        eg_button_state_t *s=&m->keys[i];const eg_board_button_t *b=&m->bindings[i];
        bool raw=false;esp_err_t e=eg_gpio_read(&s->gpio,&raw);
        if(e){m->active=false;return e;}
        if(raw!=s->raw){s->raw=raw;s->changed=now;}
        if(raw!=s->pressed && now-s->changed>=b->debounce_ms){
            s->pressed=raw;s->held=false;s->pressed_at=now;
            s->pending=raw?EG_INPUT_PRESS:EG_INPUT_RELEASE;
        }else if(raw && s->pressed && !s->held && b->hold_ms && now-s->pressed_at>=b->hold_ms){
            s->held=true;s->pending=EG_INPUT_LONG_PRESS;
        }
        e=flush(m,i);if(e)return e;
    }
    return ESP_OK;
}
esp_err_t eg_buttons_stop(eg_buttons_t *m)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    m->active=false;
    for(unsigned i=0;i<m->count;i++){
        eg_button_state_t *s=&m->keys[i];
        esp_err_t e=flush(m,i);if(e)return e;
        if(s->pressed){s->pressed=false;s->pending=EG_INPUT_RELEASE;e=flush(m,i);if(e)return e;}
    }
    return close_all(m);
}
esp_err_t eg_buttons_shutdown(eg_buttons_t *m)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    m->active=false;
    for(unsigned i=0;i<m->count;i++){m->keys[i].pressed=false;m->keys[i].pending=0;}
    return close_all(m);
}
