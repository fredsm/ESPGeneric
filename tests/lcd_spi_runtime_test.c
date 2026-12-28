#include <assert.h>
#include <string.h>
#include "eg_lcd_spi.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"

static eg_board_info_t info={.schema_version=2,.routing_verified=true};
static eg_board_lcd_spi_t board;
static bool declared=true;
static eg_resources_t registry;
static eg_capabilities_t caps;
static eg_event_bus_t events;
static eg_display_t display;
static uint8_t tile[EG_LCD_SPI_TILE_BYTES];
static bool allocated, oom, installed, attached, timeout, remove_fail;
static spi_transaction_t *pending;
static bool pending_color;
static unsigned bus_calls, gpio_calls, color_count, init_commands, last_color, dc;
static uint8_t first_color[2], last_cmd;
static const eg_board_lcd_init_t init[]={{.command=0x51,.length=1,.data={0x40},.delay_ms=1}};

const eg_board_info_t *eg_board_info(void) { return &info; }
const eg_board_lcd_spi_t *eg_board_lcd_spi(void) { return declared ? &board : NULL; }
bool eg_board_gpio_output_assignable(unsigned p) { return p>0 && p<=8; }
void *heap_caps_malloc(size_t bytes,uint32_t flags) {
    assert(bytes==sizeof(tile)&&flags==(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)&&!allocated);
    if (oom) return NULL;
    allocated=true;return tile;
}
void heap_caps_free(void *p) { assert(allocated&&p==tile&&!pending);allocated=false; }
void vTaskDelay(unsigned ticks) { assert(ticks); }
esp_err_t gpio_set_level(gpio_num_t p,uint32_t value) {
    assert(p==board.pins.reset||p==board.pins.dc);++gpio_calls;
    if (p==board.pins.dc) dc=value;
    return ESP_OK;
}
esp_err_t gpio_set_direction(gpio_num_t p,gpio_mode_t mode) {
    assert((p==board.pins.reset||p==board.pins.dc)&&mode==GPIO_MODE_OUTPUT);++gpio_calls;return ESP_OK;
}
esp_err_t gpio_reset_pin(gpio_num_t p) { assert(p==board.pins.reset||p==board.pins.dc);++gpio_calls;return ESP_OK; }
static int handle;
esp_err_t spi_bus_initialize(spi_host_device_t host,const spi_bus_config_t *b,spi_dma_chan_t dma) {
    assert(host==SPI2_HOST&&dma==SPI_DMA_CH_AUTO&&!installed&&b->max_transfer_sz==1024);
    assert(b->mosi_io_num==board.pins.d0 && b->sclk_io_num==board.pins.sclk);
    assert(b->quadwp_io_num==(board.quad?board.pins.d2:-1));
    assert(!!(b->flags&SPICOMMON_BUSFLAG_QUAD)==board.quad);++bus_calls;installed=true;return ESP_OK;
}
esp_err_t spi_bus_free(spi_host_device_t host) {assert(host==SPI2_HOST&&installed&&!attached&&!pending);installed=false;return ESP_OK;}
esp_err_t spi_bus_add_device(spi_host_device_t host,const spi_device_interface_config_t *d,spi_device_handle_t *out) {
    assert(host==SPI2_HOST&&installed&&!attached&&d->queue_size==1&&d->spics_io_num==board.pins.cs);
    assert(d->command_bits==(board.quad?8:0)&&d->address_bits==(board.quad?24:0));
    assert(d->flags&SPI_DEVICE_HALFDUPLEX);attached=true;*out=(spi_device_handle_t)&handle;return ESP_OK;
}
esp_err_t spi_bus_remove_device(spi_device_handle_t d) {
    assert(d==(spi_device_handle_t)&handle&&attached&&!pending);
    if(remove_fail)return ESP_FAIL;
    attached=false;return ESP_OK;
}
esp_err_t spi_device_get_actual_freq(spi_device_handle_t d,int *khz) {
    assert(d==(spi_device_handle_t)&handle);*khz=10000;return ESP_OK;
}
esp_err_t spi_device_queue_trans(spi_device_handle_t d,spi_transaction_t *t,TickType_t ticks) {
    assert(d==(spi_device_handle_t)&handle&&attached&&!pending&&!ticks&&t->length<=sizeof(tile)*8);
    assert(!t->length||t->tx_buffer==tile);
    if(board.quad) {
        assert(t->cmd==0x02||t->cmd==0x32);
        if(t->cmd==0x32) { assert(t->flags&SPI_TRANS_MODE_QIO);assert(t->addr==0x2c00); }
        else { assert(!t->flags);last_cmd=(uint8_t)(t->addr>>8);++init_commands; }
    } else if(!dc) {assert(t->length==8);last_cmd=tile[0];++init_commands;}
    pending_color=(board.quad&&t->cmd==0x32)||(!board.quad&&dc&&last_cmd==0x2c);
    if (pending_color) {
        if(!color_count){first_color[0]=tile[0];first_color[1]=tile[1];}
        ++color_count;last_color=(unsigned)t->length/8;
    }
    pending=t;return ESP_OK;
}
esp_err_t spi_device_get_trans_result(spi_device_handle_t d,spi_transaction_t **out,TickType_t ticks) {
    assert(d==(spi_device_handle_t)&handle&&pending&&ticks);
    if(timeout&&pending_color)return ESP_ERR_TIMEOUT;
    *out=pending;pending=NULL;return ESP_OK;
}
static void setup(bool quad,unsigned panel) {
    board=(eg_board_lcd_spi_t){.rate=10000000,.width=quad?800:128,.height=quad?480:160,
        .panel=panel,.instance=1,.quad=quad,.init=init,.init_count=quad?1:0,
        .pins={.sclk=1,.d0=2,.d1=quad?3:255,.d2=quad?4:255,.d3=quad?5:255,.cs=6,.dc=quad?255:7,.reset=8}};
    eg_resource_policy_t policy={.gpio=0x1fe,.controllers={[EG_RESOURCE_SPI-1]=2}};
    eg_resources_init(&registry,&policy);
    assert(eg_capabilities_init(&caps,0,0,EG_CAP_DISPLAY));
    eg_events_init(&events);display=(eg_display_t){0};color_count=init_commands=0;dc=0;
}
static void run(bool quad,unsigned panel) {
    setup(quad,panel);
    declared=false;assert(!eg_lcd_spi_provider(&registry,1));declared=true;
    const eg_display_provider_t *p=eg_lcd_spi_provider(&registry,1);
    assert(p&&p->info.width==board.width&&!registry.count&&!allocated&&!installed);
    assert(!eg_display_init(&display,p,&caps,&events));
    eg_resource_key_t key={EG_RESOURCE_SPI,1};
    assert(eg_resources_claim(&registry,2,&key,1));
    unsigned calls=bus_calls;
    assert(eg_display_start(&display)==ESP_ERR_INVALID_STATE&&bus_calls==calls);
    assert(eg_resources_release(&registry,2,&key,1));
    oom=true;unsigned gp=gpio_calls;
    assert(eg_display_start(&display)==ESP_ERR_NO_MEM&&!registry.count&&!allocated&&gpio_calls==gp);
    oom=false;
    assert(!eg_display_start(&display)&&allocated&&installed&&attached&&registry.count&&init_commands);
    uint8_t pixels[1600];for(unsigned i=0;i<sizeof(pixels);i+=2){pixels[i]=0x34;pixels[i+1]=0x12;}
    eg_display_region_t r={0,0,quad?800:128,quad?1:6};
    assert(!eg_display_write(&display,&r,pixels,(size_t)r.width*r.height*2));
    assert(color_count==2&&first_color[0]==0x12&&first_color[1]==0x34);
    assert(last_color==(quad?576:512));
    timeout=true;r.width=1;r.height=1;
    assert(eg_display_write(&display,&r,pixels,2)==ESP_ERR_TIMEOUT&&pending&&allocated);
    pixels[0]=0xaa;pixels[1]=0xbb;
    assert(tile[0]==0x12&&tile[1]==0x34);
    assert(eg_display_stop(&display)==ESP_ERR_TIMEOUT&&registry.count&&allocated);
    timeout=false;remove_fail=true;
    assert(eg_display_stop(&display)==ESP_FAIL&&registry.count&&allocated&&!pending);
    remove_fail=false;
    assert(!eg_display_stop(&display)&&!registry.count&&!allocated&&!installed&&!attached);
    assert(!eg_display_shutdown(&display)&&!caps.ready);
}
int main(void) {
    run(false,EG_BOARD_LCD_ST7735);run(false,EG_BOARD_LCD_ST7789);
    run(false,EG_BOARD_LCD_ILI9341);run(true,EG_BOARD_LCD_QSPI_DCS);
    return 0;
}
