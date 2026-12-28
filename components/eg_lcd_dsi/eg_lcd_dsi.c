#include "eg_lcd_dsi.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_ldo_regulator.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

typedef struct {
    eg_display_provider_t provider;
    const eg_board_lcd_dsi_t *board;
    eg_resources_t *resources;
    esp_lcd_dsi_bus_handle_t bus;
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    esp_ldo_channel_handle_t ldo;
    void *frame;
    size_t frame_bytes;
    uint8_t owner;
    bool claimed, reset_touched, active;
} dsi_t;
static dsi_t dsi;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(dsi_t)<=80,"DSI provider context budget");
#endif
static size_t keys(const eg_board_lcd_dsi_t *b,eg_resource_key_t *k)
{
    k[0]=(eg_resource_key_t){EG_RESOURCE_MIPI_DSI,0};
    k[1]=(eg_resource_key_t){EG_RESOURCE_GPIO,b->reset};
    if(b->phy_ldo){k[2]=(eg_resource_key_t){EG_RESOURCE_LDO,b->phy_ldo};return 3;}
    return 2;
}
static bool valid(const eg_board_lcd_dsi_t *b,size_t *size)
{
    const eg_board_info_t *i=eg_board_info();
    if(!b || i->schema_version!=2 || !i->routing_verified || strcmp(i->target,"esp32p4") ||
        eg_scanout_plan(&b->timing,true,i->configured_psram_mb,size) ||
        b->lanes<1 || b->lanes>2 || b->lane_mbps<100 || b->lane_mbps>1000 ||
        (b->phy_ldo!=0 && b->phy_ldo!=3) || !eg_board_gpio_output_assignable(b->reset) ||
        !b->init || !b->init_count || b->init_count>32 ||
        /* 20% lane headroom; a conservative admission limit, not PHY tuning. */
        (b->timing.pclk_hz/1000000u)*20u>(unsigned)b->lanes*b->lane_mbps) return false;
    for(unsigned j=0;j<b->init_count;j++)
        if(b->init[j].length>sizeof(b->init[j].data) || b->init[j].delay_ms>200)return false;
    return true;
}
static void delay_ms(unsigned ms){if(ms)vTaskDelay(pdMS_TO_TICKS(ms)+1);}
static esp_err_t reset_low(const eg_board_lcd_dsi_t *b)
{
    esp_err_t e=gpio_set_level(b->reset,0);
    return e?e:gpio_set_direction(b->reset,GPIO_MODE_OUTPUT);
}
static esp_err_t start(void *ctx)
{
    dsi_t *m=ctx;const eg_board_lcd_dsi_t *b=m->board;
    if(m->claimed || !valid(b,&m->frame_bytes))return ESP_ERR_INVALID_STATE;
    esp_err_t e=eg_scanout_admit(m->frame_bytes);if(e)return e;
    eg_resource_key_t k[3];size_t n=keys(b,k);
    e=eg_scanout_claim(m->resources,m->owner,k,n);if(e)return e;
    m->claimed=true;m->reset_touched=true;
    e=reset_low(b);if(e)return e;
    if(b->phy_ldo){
        const esp_ldo_channel_config_t ldo={.chan_id=b->phy_ldo,.voltage_mv=2500};
        e=esp_ldo_acquire_channel(&ldo,&m->ldo);if(e||!m->ldo)return e?e:ESP_ERR_INVALID_STATE;
    }
    delay_ms(20);
    const esp_lcd_dsi_bus_config_t bus={.bus_id=0,.num_data_lanes=b->lanes,.lane_bit_rate_mbps=b->lane_mbps};
    e=esp_lcd_new_dsi_bus(&bus,&m->bus);if(e||!m->bus)return e?e:ESP_ERR_INVALID_STATE;
    const esp_lcd_dbi_io_config_t io={.virtual_channel=0,.lcd_cmd_bits=8,.lcd_param_bits=8};
    e=esp_lcd_new_panel_io_dbi(m->bus,&io,&m->io);if(e||!m->io)return e?e:ESP_ERR_INVALID_STATE;
    const eg_board_scanout_t *t=&b->timing;
    const esp_lcd_dpi_panel_config_t panel={.virtual_channel=0,.dpi_clock_freq_mhz=t->pclk_hz/1000000u,
        .pixel_format=LCD_COLOR_PIXEL_FORMAT_RGB565,.num_fbs=1,
        .video_timing={.h_size=t->width,.v_size=t->height,
            .hsync_pulse_width=t->hsync_pulse,.hsync_back_porch=t->hsync_back,.hsync_front_porch=t->hsync_front,
            .vsync_pulse_width=t->vsync_pulse,.vsync_back_porch=t->vsync_back,.vsync_front_porch=t->vsync_front},
        .flags={.use_dma2d=false}};
    e=esp_lcd_new_panel_dpi(m->bus,&panel,&m->panel);if(e||!m->panel)return e?e:ESP_ERR_INVALID_STATE;
    e=esp_lcd_dpi_panel_get_frame_buffer(m->panel,1,&m->frame,(void **)NULL);
    if(e||!m->frame)return e?e:ESP_ERR_INVALID_STATE;
    e=gpio_set_level(b->reset,1);if(e)return e;
    delay_ms(120);
    for(unsigned j=0;j<b->init_count;j++){
        const eg_board_lcd_init_t *s=&b->init[j];
        e=esp_lcd_panel_io_tx_param(m->io,s->command,s->length?s->data:NULL,s->length);
        if(e)return e;
        delay_ms(s->delay_ms);
    }
    e=esp_lcd_panel_init(m->panel);if(!e)m->active=true;
    return e;
}
static esp_err_t stop(void *ctx)
{
    dsi_t *m=ctx;if(!m->claimed)return ESP_OK;
    m->active=false;esp_err_t e;
    if(m->reset_touched){e=reset_low(m->board);if(e)return e;}
    if(m->panel){e=esp_lcd_panel_del(m->panel);if(e)return e;m->panel=NULL;m->frame=NULL;}
    if(m->io){e=esp_lcd_panel_io_del(m->io);if(e)return e;m->io=NULL;}
    if(m->bus){e=esp_lcd_del_dsi_bus(m->bus);if(e)return e;m->bus=NULL;}
    if(m->ldo){e=esp_ldo_release_channel(m->ldo);if(e)return e;m->ldo=NULL;}
    if(m->reset_touched){e=gpio_reset_pin(m->board->reset);if(e)return e;m->reset_touched=false;}
    eg_resource_key_t k[3];size_t n=keys(m->board,k);
    if(!eg_resources_release(m->resources,m->owner,k,n))return ESP_ERR_INVALID_STATE;
    m->claimed=false;return ESP_OK;
}
static esp_err_t write(void *ctx,const eg_display_region_t *r,const void *p,size_t n)
{
    dsi_t *m=ctx;return m->active?eg_scanout_write(&m->board->timing,m->frame,m->frame_bytes,r,p,n):ESP_ERR_INVALID_STATE;
}
const eg_display_provider_t *eg_lcd_dsi_provider(eg_resources_t *r,uint8_t owner)
{
    const eg_board_lcd_dsi_t *b=eg_board_lcd_dsi();size_t bytes;
    if(!r || owner>=EG_RESOURCE_OWNER_LIMIT || !valid(b,&bytes) || dsi.claimed)return NULL;
    dsi=(dsi_t){.board=b,.resources=r,.owner=owner,.frame_bytes=bytes};
    dsi.provider=(eg_display_provider_t){start,stop,write,&dsi,{b->timing.width,b->timing.height,EG_DISPLAY_RGB565}};
    return &dsi.provider;
}
