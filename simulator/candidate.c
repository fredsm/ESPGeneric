/* LVGL 9.5.0 comparison only. Single partial buffer, no second scanout.
 * Reuse the same input dispatcher and modal keyboard as the packet run. */
#include "runner.h"
#include "lvgl.h"
#include <stdio.h>
/* Optional instrumentation in the Callisto-patched LVGL cache. */
uint32_t twatch_lvgl_timer_begin(void){return 0;}
void twatch_lvgl_timer_end(lv_timer_t *timer,lv_timer_cb_t cb,uint32_t token)
{(void)timer;(void)cb;(void)token;}
static lv_display_t *screen;
static eg_display_t *output;
static bool failed;
static uint16_t strip[1024*4];
static lv_obj_t *tiles[SH_MAX_CELLS],*labels[SH_MAX_CELLS];
static const lv_font_t *font(unsigned scale)
{
    if(scale<=1)return &lv_font_montserrat_14;
    if(scale==2)return &lv_font_montserrat_20;
    if(scale==3)return &lv_font_montserrat_28;
    return &lv_font_montserrat_40;
}
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *data)
{
    eg_display_region_t region={a->x1,a->y1,a->x2-a->x1+1,a->y2-a->y1+1};
    if(!failed && eg_display_write(output,&region,data,2u*region.width*region.height))failed=true;
    lv_display_flush_ready(d);
}
void candidate_start(void)
{
    lv_init();
    screen=lv_display_create(shell.w,shell.h);
    lv_display_set_color_format(screen,LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(screen,strip,NULL,sizeof(strip),LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(screen,flush);
    lv_obj_t *root=lv_screen_active();
    lv_obj_remove_style_all(root);
    lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(root,lv_color_hex(eg_shell_color(SH_BASE,false)),0);
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
}
void candidate_draw(eg_display_t *d)
{
    output=d;failed=false;
    lv_obj_t *root=lv_screen_active();
    for(unsigned i=1;i<SH_MAX_CELLS;i++){
        if(i>=shell.count){
            if(tiles[i])lv_obj_add_flag(tiles[i],LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        if(!(shell.dirty&(1u<<i)))continue;
        eg_shell_cell_t *c=&shell.cells[i];
        if(!tiles[i]){
            tiles[i]=lv_obj_create(root);
            lv_obj_remove_style_all(tiles[i]);
            lv_obj_remove_flag(tiles[i],LV_OBJ_FLAG_SCROLLABLE);
            labels[i]=lv_label_create(tiles[i]);
        }
        lv_obj_t *t=tiles[i],*l=labels[i];
        lv_obj_remove_flag(t,LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(t,c->box.x,c->box.y);
        lv_obj_set_size(t,c->box.width,c->box.height);
        lv_obj_set_style_radius(t,c->action?12:0,0);
        lv_obj_set_style_bg_color(t,lv_color_hex(eg_shell_color(c->style,false)),0);
        lv_obj_set_style_bg_opa(t,LV_OPA_COVER,0);
        lv_obj_set_style_text_color(l,lv_color_hex(eg_shell_color(c->style,true)),0);
        unsigned scale=c->scale;
        while(scale>1){
            lv_point_t size;
            lv_text_get_size(&size,c->text,font(scale),0,0,2048,LV_TEXT_FLAG_NONE);
            if(size.x<=c->box.width-4 && size.y<=c->box.height)break;
            scale--;
        }
        lv_obj_set_style_text_font(l,font(scale),0);
        lv_label_set_text(l,c->text);
        lv_obj_center(l);
    }
    if(shell.dirty&1u)lv_obj_invalidate(root);
    lv_refr_now(screen);
    if(failed){
        if(eg_display_stop(d) || eg_display_start(d))return;
        failed=false;lv_obj_invalidate(root);lv_refr_now(screen);
    }
}
void candidate_stop(void)
{
    lv_mem_monitor_t m;lv_mem_monitor(&m);
    printf("lvgl_pool=%lu lvgl_peak=%lu strip=%lu largest_free=%lu\n",
           (unsigned long)m.total_size,(unsigned long)m.max_used,
           (unsigned long)sizeof(strip),(unsigned long)m.free_biggest_size);
    lv_display_delete(screen);
    lv_deinit();
}
