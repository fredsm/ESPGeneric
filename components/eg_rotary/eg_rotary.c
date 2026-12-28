#include "eg_rotary.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_rotary_t)<=112,"encoder context budget");
#endif
static bool valid(const char *id)
{
    const eg_board_device_t *d=id?eg_board_find_device(id):NULL;
    return d && d->kind==EG_BOARD_GPIO && !d->config.gpio.output && !strcmp(d->driver,"gpio");
}
static bool ready(const eg_rotary_t *m)
{
    return m && m->initialized && eg_input_writable(m->input);
}
esp_err_t eg_rotary_init(eg_rotary_t *m,eg_input_t *input,eg_resources_t *r,uint8_t owner)
{
    if(!m || !r || owner>=EG_RESOURCE_OWNER_LIMIT)return ESP_ERR_INVALID_ARG;
    if(m->initialized || !eg_input_writable(input))return ESP_ERR_INVALID_STATE;
    const eg_board_encoder_t *b=eg_board_encoder();
    if(b && (!eg_board_info()->routing_verified || !valid(b->a) || !valid(b->b) ||
        !strcmp(b->a,b->b) || (b->transitions!=2 && b->transitions!=4)))return ESP_ERR_INVALID_ARG;
    *m=(eg_rotary_t){.input=input,.resources=r,.binding=b,.owner=owner,.initialized=true};
    return ESP_OK;
}
static esp_err_t close_all(eg_rotary_t *m)
{
    esp_err_t first=ESP_OK;
    for(unsigned k=2;k>0;k--){
        unsigned i=k-1;uint8_t bit=(uint8_t)(1u<<i);
        if(!(m->attempted&bit))continue;
        esp_err_t e=eg_gpio_close(&m->phases[i]);
        if(e){if(!first)first=e;}else m->attempted&=(uint8_t)~bit;
    }
    return first;
}
static esp_err_t sample(eg_rotary_t *m,uint8_t *out)
{
    bool a,b;esp_err_t e=eg_gpio_read(&m->phases[0],&a);
    if(e)return e;
    e=eg_gpio_read(&m->phases[1],&b);
    if(!e)*out=(uint8_t)((a?2u:0u)|(b?1u:0u));
    return e;
}
esp_err_t eg_rotary_start(eg_rotary_t *m)
{
    if(!ready(m) || m->active || m->attempted)return ESP_ERR_INVALID_STATE;
    if(!m->binding)return ESP_ERR_NOT_SUPPORTED;
    const char *ids[]={m->binding->a,m->binding->b};
    if(m->resources->count+2u>EG_RESOURCE_LIMIT)return ESP_ERR_INVALID_STATE;
    for(unsigned i=0;i<2;i++){
        const eg_board_device_t *d=eg_board_find_device(ids[i]);
        if(!d || !eg_board_gpio_assignable(d->config.gpio.pin) || d->config.gpio.pin>=64 ||
            !(m->resources->policy.gpio&(UINT64_C(1)<<d->config.gpio.pin)) ||
            eg_resources_owner(m->resources,(eg_resource_key_t){EG_RESOURCE_GPIO,d->config.gpio.pin})!=EG_RESOURCE_NO_OWNER)
            return ESP_ERR_INVALID_STATE;
    }
    for(unsigned i=0;i<2;i++){
        m->phases[i]=(eg_gpio_t){0};
        m->attempted|=(uint8_t)(1u<<i);
        esp_err_t e=eg_gpio_open(&m->phases[i],m->resources,m->owner,ids[i]);
        if(e){(void)close_all(m);return e;}
    }
    esp_err_t e=sample(m,&m->last);
    if(e){(void)close_all(m);return e;}
    m->quarter_steps=0;m->pending=0;m->active=true;
    return ESP_OK;
}
static esp_err_t flush(eg_rotary_t *m)
{
    if(!m->pending)return ESP_OK;
    const eg_input_event_t event={.source=EG_INPUT_ENCODER,.kind=EG_INPUT_ROTATE,.value=m->pending};
    esp_err_t e=eg_input_submit(m->input,&event);
    if(!e)m->pending=0;
    return e;
}
esp_err_t eg_rotary_poll(eg_rotary_t *m)
{
    if(!ready(m) || !m->active)return ESP_ERR_INVALID_STATE;
    esp_err_t e=flush(m);if(e)return e;
    uint8_t state;e=sample(m,&state);
    if(e){m->active=false;return e;}
    if(state==m->last)return ESP_OK;
    static const int8_t steps[16]={0,1,-1,0,-1,0,0,1,1,0,0,-1,0,-1,1,0};
    if((state^m->last)==3u)m->quarter_steps=0;
    else m->quarter_steps+=steps[4u*m->last+state];
    m->last=state;
    int8_t threshold=(int8_t)m->binding->transitions;
    if(m->quarter_steps>=threshold || m->quarter_steps<=-threshold){
        m->pending=(m->quarter_steps>0)!=m->binding->invert?1:-1;
        m->quarter_steps=0;
    }
    return flush(m);
}
esp_err_t eg_rotary_stop(eg_rotary_t *m)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    m->active=false;
    esp_err_t e=flush(m);return e?e:close_all(m);
}
esp_err_t eg_rotary_shutdown(eg_rotary_t *m)
{
    if(!ready(m))return ESP_ERR_INVALID_STATE;
    m->active=false;m->pending=0;
    return close_all(m);
}
