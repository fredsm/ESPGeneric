#include "eg_touch_transform.h"

bool eg_touch_transform_valid(const eg_board_touch_t *t)
{
    return t && t->width && t->width<=4096 && t->height && t->height<=4096 &&
        t->x_min<t->x_max && t->x_max<=4095 && t->y_min<t->y_max && t->y_max<=4095;
}
static uint16_t scale(uint16_t v,uint16_t lo,uint16_t hi,uint16_t n)
{
    if(v<=lo)return 0;
    if(v>=hi)return n-1;
    uint32_t span=hi-lo;
    return (uint16_t)(((uint32_t)(v-lo)*(n-1u)+span/2u)/span);
}
esp_err_t eg_touch_transform(const eg_board_touch_t *t,uint16_t x,uint16_t y,
                             bool clamp,eg_touch_sample_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_touch_sample_t){0};
    if(!eg_touch_transform_valid(t))return ESP_ERR_INVALID_ARG;
    if(x>4095 || y>4095 || (!clamp && (x<t->x_min || x>t->x_max || y<t->y_min || y>t->y_max)))
        return ESP_ERR_INVALID_RESPONSE;
    uint16_t a=scale(x,t->x_min,t->x_max,t->swap_xy?t->height:t->width);
    uint16_t b=scale(y,t->y_min,t->y_max,t->swap_xy?t->width:t->height);
    uint16_t lx=t->swap_xy?b:a, ly=t->swap_xy?a:b;
    *out=(eg_touch_sample_t){t->invert_x?t->width-1-lx:lx,t->invert_y?t->height-1-ly:ly,true};
    return ESP_OK;
}
