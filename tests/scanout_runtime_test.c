#include <assert.h>
#ifdef EG_LIMIT_SCANOUT_MAX
#include "eg_pressure.h"
static unsigned denied;
void eg_work_refused(unsigned reason){assert(reason==EG_REFUSE_SCANOUT);++denied;}
#endif
#include <string.h>
#include "eg_lcd_rgb.h"
#include "eg_lcd_dsi.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_ldo_regulator.h"
#include "esp_heap_caps.h"
#include "esp_cache.h"
#include "driver/gpio.h"
#include "freertos/task.h"

static eg_board_info_t info={.schema_version=2,.routing_verified=true,.target="esp32p4",.configured_psram_mb=8};
static const eg_board_scanout_t timing={.pclk_hz=24000000,.framebuffer_limit_bytes=768000,
    .width=800,.height=480,.hsync_pulse=4,.hsync_back=40,.hsync_front=20,.vsync_pulse=4,.vsync_back=8,.vsync_front=8};
static eg_board_lcd_rgb_t rb;
static eg_board_lcd_dsi_t db;
static const eg_board_lcd_init_t seq[]={{.command=0x3a,.length=1,.data={0x55}},
    {.command=0x11,.delay_ms=120},{.command=0x29,.delay_ms=20}};
static eg_resources_t res;
static uint8_t frame[768000];
static size_t largest=sizeof(frame),free_psram=sizeof(frame)+EG_SCANOUT_PSRAM_RESERVE;
static bool rgb_installed,dsi_installed,io_installed,bus_installed,ldo_installed,active,panel_on,fail_cache,fail_del,fail_init,fail_dsi_io;
static unsigned calls,cache_calls,commands,reset_level;
static void *flush_ptr;static size_t flush_len;
static struct panel_stub {int kind;} panel;
static struct bus_stub {int unused;} bus;
static struct io_stub {int unused;} io;
static struct ldo_stub {int unused;} ldo;

const eg_board_info_t *eg_board_info(void){return &info;}
const eg_board_lcd_rgb_t *eg_board_lcd_rgb(void){return &rb;}
const eg_board_lcd_dsi_t *eg_board_lcd_dsi(void){return &db;}
bool eg_board_gpio_output_assignable(unsigned pin){return pin>0&&pin<=30;}
void heap_caps_get_info(multi_heap_info_t *h,uint32_t caps){
    assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_DMA|MALLOC_CAP_8BIT));
    *h=(multi_heap_info_t){.largest_free_block=largest,.total_free_bytes=free_psram};
}
esp_err_t esp_cache_msync(void *p,size_t n,int flags){
    assert(flags==(ESP_CACHE_MSYNC_FLAG_DIR_C2M|ESP_CACHE_MSYNC_FLAG_UNALIGNED));
    assert((uint8_t *)p>=frame && (uint8_t *)p+n<=frame+sizeof(frame));
    flush_ptr=p;flush_len=n;cache_calls++;
    return fail_cache?ESP_FAIL:ESP_OK;
}
esp_err_t esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t *c,esp_lcd_panel_handle_t *p){
    assert(!rgb_installed&&!dsi_installed&&!active&&res.count==22&&c->clk_src==LCD_CLK_SRC_DEFAULT);
    assert(c->num_fbs==1&&c->bits_per_pixel==16&&c->data_width==16&&!c->bounce_buffer_size_px&&c->flags.fb_in_psram);
    assert(c->timings.h_res==800&&c->timings.v_res==480&&c->timings.pclk_hz==24000000);
    for(unsigned k=0;k<16;k++)assert(c->data_gpio_nums[k]==(int)k+1);
    calls++;rgb_installed=true;panel.kind=1;*p=&panel;memset(frame,0,sizeof(frame));return ESP_OK;
}
esp_err_t esp_lcd_rgb_panel_get_frame_buffer(esp_lcd_panel_handle_t p,uint32_t n,void **fb,...){
    assert(p==&panel&&rgb_installed&&n==1);*fb=frame;return ESP_OK;}
esp_err_t esp_lcd_panel_reset(esp_lcd_panel_handle_t p){assert(p==&panel&&rgb_installed);return ESP_OK;}
esp_err_t esp_lcd_panel_init(esp_lcd_panel_handle_t p){
    assert(p==&panel&&!active&&(rgb_installed||dsi_installed));
    if(fail_init)return ESP_FAIL;
    if(dsi_installed)assert(commands==3&&reset_level==1);
    active=true;return ESP_OK;}
esp_err_t esp_lcd_panel_disp_on_off(esp_lcd_panel_handle_t p,bool on){
    assert(p==&panel&&rgb_installed);if(on)assert(active);panel_on=on;return ESP_OK;}
esp_err_t esp_lcd_panel_del(esp_lcd_panel_handle_t p){
    assert(p==&panel&&!panel_on);
    if(fail_del)return ESP_FAIL;
    if(dsi_installed)assert(reset_level==0&&bus_installed&&io_installed);
    rgb_installed=dsi_installed=active=false;return ESP_OK;}
esp_err_t gpio_set_level(gpio_num_t p,uint32_t level){assert(p==db.reset);reset_level=level;return ESP_OK;}
esp_err_t gpio_set_direction(gpio_num_t p,gpio_mode_t mode){assert(p==db.reset&&mode==GPIO_MODE_OUTPUT);return ESP_OK;}
esp_err_t gpio_reset_pin(gpio_num_t p){assert(p==db.reset&&!ldo_installed&&!bus_installed&&!reset_level);return ESP_OK;}
void vTaskDelay(TickType_t ticks){assert(ticks);}
esp_err_t esp_ldo_acquire_channel(const esp_ldo_channel_config_t *c,esp_ldo_channel_handle_t *h){
    assert(!ldo_installed&&c->chan_id==3&&c->voltage_mv==2500&&res.count==3&&!reset_level);
    ldo_installed=true;*h=&ldo;return ESP_OK;}
esp_err_t esp_ldo_release_channel(esp_ldo_channel_handle_t h){
    assert(h==&ldo&&ldo_installed&&!bus_installed);ldo_installed=false;return ESP_OK;}
esp_err_t esp_lcd_new_dsi_bus(const esp_lcd_dsi_bus_config_t *c,esp_lcd_dsi_bus_handle_t *b){
    assert(!bus_installed&&ldo_installed&&c->bus_id==0&&c->num_data_lanes==2&&c->lane_bit_rate_mbps==500);
    calls++;bus_installed=true;*b=&bus;return ESP_OK;}
esp_err_t esp_lcd_del_dsi_bus(esp_lcd_dsi_bus_handle_t b){
    assert(b==&bus&&bus_installed&&!io_installed&&!dsi_installed);bus_installed=false;return ESP_OK;}
esp_err_t esp_lcd_new_panel_io_dbi(esp_lcd_dsi_bus_handle_t b,const esp_lcd_dbi_io_config_t *c,esp_lcd_panel_io_handle_t *i){
    assert(b==&bus&&bus_installed&&!io_installed&&!c->virtual_channel&&c->lcd_cmd_bits==8&&c->lcd_param_bits==8);
    if(fail_dsi_io)return ESP_FAIL;
    io_installed=true;*i=&io;return ESP_OK;}
esp_err_t esp_lcd_panel_io_del(esp_lcd_panel_io_handle_t i){
    assert(i==&io&&io_installed&&!dsi_installed);io_installed=false;return ESP_OK;}
esp_err_t esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t b,const esp_lcd_dpi_panel_config_t *c,esp_lcd_panel_handle_t *p){
    assert(b==&bus&&bus_installed&&io_installed&&!dsi_installed&&!active&&c->num_fbs==1&&!c->flags.use_dma2d);
    assert(c->dpi_clock_freq_mhz==24&&c->video_timing.h_size==db.timing.width&&c->video_timing.v_size==db.timing.height&&c->pixel_format==LCD_COLOR_PIXEL_FORMAT_RGB565);
    dsi_installed=true;panel.kind=2;*p=&panel;memset(frame,0,sizeof(frame));commands=0;return ESP_OK;}
esp_err_t esp_lcd_dpi_panel_get_frame_buffer(esp_lcd_panel_handle_t p,uint32_t n,void **fb,...){
    assert(p==&panel&&dsi_installed&&n==1);*fb=frame;return ESP_OK;}
esp_err_t esp_lcd_panel_io_tx_param(esp_lcd_panel_io_handle_t i,int cmd,const void *p,size_t n){
    assert(i==&io&&io_installed&&reset_level&&commands<3&&cmd==seq[commands].command&&n==seq[commands].length);
    if(n)assert(!memcmp(p,seq[commands].data,n));
    commands++;return ESP_OK;}
static void run(bool dsi){
    eg_display_t d={0};eg_capabilities_t caps;assert(eg_capabilities_init(&caps,0,0,EG_CAP_DISPLAY));
    eg_resource_policy_t policy={.gpio=UINT64_C(0x7ffffffe),.controllers={
        [EG_RESOURCE_LCD_RGB-1]=1,[EG_RESOURCE_MIPI_DSI-1]=1,[EG_RESOURCE_LDO-1]=8}};
    eg_resources_init(&res,&policy);
    const eg_display_provider_t *p=dsi?eg_lcd_dsi_provider(&res,1):eg_lcd_rgb_provider(&res,1);
    const eg_board_scanout_t *t=dsi?&db.timing:&rb.timing;
    assert(p&&p->info.width==t->width&&p->info.height==t->height&&!res.count);
    assert(!eg_display_init(&d,p,&caps,NULL));unsigned before=calls;
    largest--;assert(eg_display_start(&d)==ESP_ERR_NO_MEM&&!res.count&&calls==before);largest++;
    free_psram--;assert(eg_display_start(&d)==ESP_ERR_NO_MEM&&!res.count&&calls==before);free_psram++;
    eg_resource_key_t key={dsi?EG_RESOURCE_MIPI_DSI:EG_RESOURCE_LCD_RGB,0};
    assert(eg_resources_claim(&res,1,&key,1));assert(eg_display_start(&d)==ESP_ERR_INVALID_STATE&&calls==before);
    assert(eg_resources_release(&res,1,&key,1));
    if(dsi){fail_dsi_io=true;assert(eg_display_start(&d)==ESP_FAIL&&!res.count&&!ldo_installed&&!bus_installed);fail_dsi_io=false;}
    fail_init=true;assert(eg_display_start(&d)==ESP_FAIL&&!res.count&&!active&&!rgb_installed&&!dsi_installed);fail_init=false;
    assert(!eg_display_start(&d)&&active&&(caps.ready&EG_CAP_DISPLAY));
    uint8_t pixels[]={0,0x34,0x12,0x78,0x56,0xbc,0x9a,0xf0,0xde};
    eg_display_region_t r={t->width-3,t->height-2,2,2};
    size_t stride=t->width*2u;
    uint8_t *row=frame+r.y*stride;
    uint8_t *first=row+r.x*2u;
    assert(!eg_display_write(&d,&r,pixels+1,8));
    assert(flush_ptr==row&&flush_len==stride*2);
    assert(!memcmp(first,pixels+1,4)&&!memcmp(first+stride,pixels+5,4));
    assert(first[-2]==0&&first[4]==0);
    memset(pixels,0,sizeof(pixels));assert(first[0]==0x34);
    fail_cache=true;assert(eg_display_write(&d,&r,pixels+1,8)==ESP_FAIL&&d.state==EG_DISPLAY_FAULT);
    fail_cache=false;fail_del=true;assert(eg_display_stop(&d)==ESP_FAIL&&res.count);
    fail_del=false;assert(!eg_display_stop(&d)&&!res.count&&!active&&!ldo_installed&&!bus_installed);
}
int main(void){
#ifdef EG_LIMIT_SCANOUT_MAX
    largest+=16;free_psram+=16;
    assert(eg_scanout_admit(sizeof(frame)+16)==ESP_ERR_NO_MEM);
    assert(denied==1);
    largest-=16;free_psram-=16;
#endif
    rb=(eg_board_lcd_rgb_t){.timing=timing,.pclk=17,.hsync=18,.vsync=19,.de=20,.disp=21};
    for(unsigned k=0;k<16;k++)rb.data[k]=k+1;
    db=(eg_board_lcd_dsi_t){.timing=timing,.lanes=2,.lane_mbps=500,.reset=22,.phy_ldo=3,.init=seq,.init_count=3};
    size_t n;assert(!eg_scanout_plan(&timing,false,8,&n)&&n==sizeof(frame));
    eg_board_scanout_t bad=timing;bad.width=65532;assert(eg_scanout_plan(&bad,false,8,&n)==ESP_ERR_INVALID_ARG&&!n);
    bad=timing;bad.framebuffer_limit_bytes--;assert(eg_scanout_plan(&bad,true,8,&n)==ESP_ERR_INVALID_SIZE);
    assert(eg_scanout_plan(&timing,false,0,&n)==ESP_ERR_NO_MEM);
    assert(!eg_scanout_plan(&timing,true,1,&n)); /* exactly 1 MiB is adequate for 750 KiB + 256 KiB */
    info.target="esp32s3";assert(!eg_lcd_dsi_provider(&res,1));info.target="esp32p4";
    rb.data[0]=rb.pclk;assert(!eg_lcd_rgb_provider(&res,1));rb.data[0]=1;
    db.lane_mbps=100;assert(!eg_lcd_dsi_provider(&res,1));db.lane_mbps=500;
    run(false);run(true);assert(cache_calls==4);
    info.configured_psram_mb=32;
    db.timing.width=480;db.timing.height=800;
    run(true);assert(cache_calls==6);
    return 0;
}
