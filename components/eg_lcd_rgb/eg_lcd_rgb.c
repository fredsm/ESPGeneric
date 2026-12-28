#include "eg_lcd_rgb.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"

typedef struct {
    eg_display_provider_t provider;
    const eg_board_lcd_rgb_t *board;
    eg_resources_t *resources;
    esp_lcd_panel_handle_t panel;
    void *frame;
    size_t frame_bytes;
    uint8_t owner;
    bool claimed, active;
} rgb_t;
static rgb_t rgb;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(rgb_t)<=64,"RGB provider context budget");
#endif

static size_t keys(const eg_board_lcd_rgb_t *b,eg_resource_key_t *k)
{
    size_t n=0;
    k[n++]=(eg_resource_key_t){EG_RESOURCE_LCD_RGB,0};
    const uint8_t pins[]={b->pclk,b->hsync,b->vsync,b->de,b->disp};
    for(size_t i=0;i<sizeof(pins);i++) if(pins[i]!=EG_BOARD_NO_PIN)
        k[n++]=(eg_resource_key_t){EG_RESOURCE_GPIO,pins[i]};
    for(size_t i=0;i<16;i++) k[n++]=(eg_resource_key_t){EG_RESOURCE_GPIO,b->data[i]};
    return n;
}
static bool valid(const eg_board_lcd_rgb_t *b,size_t *size)
{
    const eg_board_info_t *i=eg_board_info();
    if(!b || i->schema_version!=2 || !i->routing_verified ||
        eg_scanout_plan(&b->timing,false,i->configured_psram_mb,size) ||
        b->pclk==EG_BOARD_NO_PIN || b->hsync==EG_BOARD_NO_PIN ||
        b->vsync==EG_BOARD_NO_PIN || b->de==EG_BOARD_NO_PIN ||
        (b->disp==EG_BOARD_NO_PIN && b->disp_active_low)) return false;
    eg_resource_key_t k[22];size_t n=keys(b,k);
    for(size_t a=1;a<n;a++){
        if(!eg_board_gpio_output_assignable(k[a].index)) return false;
        for(size_t j=1;j<a;j++) if(k[a].index==k[j].index) return false;
    }
    return true;
}
static int pin(uint8_t x){return x==EG_BOARD_NO_PIN?-1:x;}
static esp_err_t start(void *ctx)
{
    rgb_t *m=ctx; const eg_board_lcd_rgb_t *b=m->board;
    if(m->claimed || !valid(b,&m->frame_bytes)) return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_scanout_admit(m->frame_bytes);if(e) return e;
    eg_resource_key_t k[22];size_t n=keys(b,k);
    e=eg_scanout_claim(m->resources,m->owner,k,n);if(e) return e;
    m->claimed=true;
    const eg_board_scanout_t *t=&b->timing;
    esp_lcd_rgb_panel_config_t c={
        .clk_src=LCD_CLK_SRC_DEFAULT,.data_width=16,.bits_per_pixel=16,.num_fbs=1,
        .bounce_buffer_size_px=0,.pclk_gpio_num=pin(b->pclk),.hsync_gpio_num=pin(b->hsync),
        .vsync_gpio_num=pin(b->vsync),.de_gpio_num=pin(b->de),.disp_gpio_num=pin(b->disp),
        .timings={.pclk_hz=t->pclk_hz,.h_res=t->width,.v_res=t->height,
            .hsync_pulse_width=t->hsync_pulse,.hsync_back_porch=t->hsync_back,.hsync_front_porch=t->hsync_front,
            .vsync_pulse_width=t->vsync_pulse,.vsync_back_porch=t->vsync_back,.vsync_front_porch=t->vsync_front,
            .flags={.hsync_idle_low=b->hsync_idle_low,.vsync_idle_low=b->vsync_idle_low,
                .de_idle_high=b->de_idle_high,.pclk_active_neg=b->pclk_active_neg,.pclk_idle_high=b->pclk_idle_high}},
        .flags={.fb_in_psram=1,.disp_active_low=b->disp_active_low}
    };
    for(unsigned j=0;j<16;j++) c.data_gpio_nums[j]=b->data[j];
    e=esp_lcd_new_rgb_panel(&c,&m->panel);if(e || !m->panel) return e?e:ESP_ERR_INVALID_STATE;
    e=esp_lcd_rgb_panel_get_frame_buffer(m->panel,1,&m->frame,(void **)NULL);
    if(e || !m->frame) return e?e:ESP_ERR_INVALID_STATE;
    if(b->disp!=EG_BOARD_NO_PIN){e=esp_lcd_panel_disp_on_off(m->panel,false);if(e)return e;}
    e=esp_lcd_panel_reset(m->panel);if(!e)e=esp_lcd_panel_init(m->panel);
    if(!e && b->disp!=EG_BOARD_NO_PIN)e=esp_lcd_panel_disp_on_off(m->panel,true);
    if(!e)m->active=true;
    return e;
}
static esp_err_t stop(void *ctx)
{
    rgb_t *m=ctx;if(!m->claimed)return ESP_OK;
    m->active=false;
    if(m->panel){
        esp_err_t e=ESP_OK;
        if(m->board->disp!=EG_BOARD_NO_PIN)e=esp_lcd_panel_disp_on_off(m->panel,false);
        if(e)return e;
        e=esp_lcd_panel_del(m->panel);if(e)return e;
        m->panel=NULL;m->frame=NULL;
    }
    eg_resource_key_t k[22];size_t n=keys(m->board,k);
    if(!eg_resources_release(m->resources,m->owner,k,n))return ESP_ERR_INVALID_STATE;
    m->claimed=false;return ESP_OK;
}
static esp_err_t write(void *ctx,const eg_display_region_t *r,const void *p,size_t n)
{
    rgb_t *m=ctx;
    return m->active?eg_scanout_write(&m->board->timing,m->frame,m->frame_bytes,r,p,n):ESP_ERR_INVALID_STATE;
}
const eg_display_provider_t *eg_lcd_rgb_provider(eg_resources_t *r,uint8_t owner)
{
    const eg_board_lcd_rgb_t *b=eg_board_lcd_rgb();size_t bytes;
    if(!r || owner>=EG_RESOURCE_OWNER_LIMIT || !valid(b,&bytes) || rgb.claimed)return NULL;
    rgb=(rgb_t){.board=b,.resources=r,.owner=owner,.frame_bytes=bytes};
    rgb.provider=(eg_display_provider_t){start,stop,write,&rgb,{b->timing.width,b->timing.height,EG_DISPLAY_RGB565}};
    return &rgb.provider;
}
