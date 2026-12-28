#include "eg_lcd_spi.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

/* One explicit dedicated bus. No changes to eg_spi FIFO buffers or any
 * other driver's native controller/descriptor lifetime. */
typedef struct {
    eg_display_provider_t provider;
    const eg_board_lcd_spi_t *board;
    eg_resources_t *resources;
    spi_device_handle_t device;
    spi_transaction_t transaction;
    uint8_t *tile;
    uint8_t owner;
    bool claimed, pins_touched, installed, registration_attempted, pending, quarantined, active;
} lcd_t;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(lcd_t)<=160, "LCD native context must remain compact");
#endif
static lcd_t lcd;

static size_t keys(const eg_board_lcd_spi_t *b, eg_resource_key_t *out)
{
    const uint8_t pins[]={b->pins.sclk,b->pins.d0,b->pins.d1,b->pins.d2,
                          b->pins.d3,b->pins.cs,b->pins.dc,b->pins.reset};
    size_t n=0;
    out[n++]=(eg_resource_key_t){EG_RESOURCE_SPI,b->instance};
    for (size_t i=0;i<sizeof(pins);++i)
        if (pins[i]!=EG_BOARD_NO_PIN) out[n++]=(eg_resource_key_t){EG_RESOURCE_GPIO,pins[i]};
    return n;
}

static bool valid(const eg_board_lcd_spi_t *b)
{
    const eg_board_info_t *info=eg_board_info();
    if (!b || !info->routing_verified || info->schema_version!=2 ||
        (b->instance!=SPI2_HOST && b->instance!=SPI3_HOST) ||
        b->rate<1000000 || b->rate>40000000 || b->panel>EG_BOARD_LCD_QSPI_DCS ||
        b->quad!=(b->panel==EG_BOARD_LCD_QSPI_DCS) ||
        !b->width || !b->height || b->init_count>32 ||
        (b->init_count && !b->init) || (b->quad && !b->init_count) ||
        (b->madctl&~0xe8)) return false;
    unsigned limit=b->quad ? 1024 : b->panel==EG_BOARD_LCD_ST7735 ? 162 : 320;
    if ((unsigned)b->width+b->x_offset>limit ||
        (unsigned)b->height+b->y_offset>limit) return false;
    if ((b->pins.dc==EG_BOARD_NO_PIN)!=b->quad ||
        (b->pins.d1!=EG_BOARD_NO_PIN)!=b->quad ||
        (b->pins.d2!=EG_BOARD_NO_PIN)!=b->quad ||
        (b->pins.d3!=EG_BOARD_NO_PIN)!=b->quad ||
        b->pins.d0==EG_BOARD_NO_PIN || b->pins.sclk==EG_BOARD_NO_PIN ||
        b->pins.cs==EG_BOARD_NO_PIN || b->pins.reset==EG_BOARD_NO_PIN) return false;
    eg_resource_key_t k[9]; size_t n=keys(b,k);
    for (size_t i=1;i<n;++i) {
        if (!eg_board_gpio_output_assignable(k[i].index)) return false;
        for (size_t j=1;j<i;++j) if (k[i].index==k[j].index) return false;
    }
    for (unsigned i=0;i<b->init_count;++i)
        if (b->init[i].length>sizeof(b->init[i].data) || b->init[i].delay_ms>200) return false;
    return true;
}

static esp_err_t finish(lcd_t *m)
{
    spi_transaction_t *done=NULL;
    TickType_t ticks=pdMS_TO_TICKS(250);
    esp_err_t err=spi_device_get_trans_result(m->device,&done,ticks ? ticks : 1);
    if (err==ESP_ERR_TIMEOUT) return err;
    if (err!=ESP_OK || done!=&m->transaction) {
        m->quarantined=true;
        return err ? err : ESP_ERR_INVALID_STATE;
    }
    m->pending=false;
    return ESP_OK;
}

/* The DMA descriptor and tile are retained on timeout. No caller buffer
 * reaches the SDK; even the command bytes use the same bounded tile. */
static esp_err_t send(lcd_t *m, uint8_t command, const uint8_t *data, size_t bytes, bool color)
{
    if (!m->device || !m->tile || m->pending || m->quarantined ||
        bytes>EG_LCD_SPI_TILE_BYTES || (bytes && !data)) return ESP_ERR_INVALID_STATE;
    if (bytes && data!=m->tile) memcpy(m->tile,data,bytes);
    m->transaction=(spi_transaction_t){.length=bytes*8,.tx_buffer=bytes ? m->tile : NULL};
    if (m->board->quad) {
        m->transaction.cmd=color ? 0x32 : 0x02;
        m->transaction.addr=(uint32_t)command<<8;
        if (color) m->transaction.flags=SPI_TRANS_MODE_QIO;
    }
    esp_err_t err=spi_device_queue_trans(m->device,&m->transaction,0);
    if (err) return err;
    m->pending=true;
    return finish(m);
}

static esp_err_t command(lcd_t *m,uint8_t cmd,const uint8_t *data,size_t len,bool color)
{
    if (m->board->quad) return send(m,cmd,data,len,color);
    esp_err_t err=gpio_set_level(m->board->pins.dc,0);
    if (!err) err=send(m,0,&cmd,1,false);
    if (!err && len) {
        err=gpio_set_level(m->board->pins.dc,1);
        if (!err) err=send(m,0,data,len,color);
    }
    return err;
}

/* SPI command bytes overwrite the shared DMA tile, so color conversion
 * must happen after window programming and the 0x2c command. */
static esp_err_t window(lcd_t *m,unsigned x,unsigned y,unsigned w,unsigned h)
{
    x+=m->board->x_offset; y+=m->board->y_offset;
    unsigned xe=x+w-1, ye=y+h-1;
    uint8_t data[]={x>>8,x,xe>>8,xe};
    esp_err_t err=command(m,0x2a,data,4,false);
    data[0]=y>>8;data[1]=y;data[2]=ye>>8;data[3]=ye;
    return err ? err : command(m,0x2b,data,4,false);
}

static void delay_ms(unsigned ms)
{
    if (ms) vTaskDelay(pdMS_TO_TICKS(ms)+1);
}
static esp_err_t output(uint8_t pin)
{
    esp_err_t err=gpio_set_level(pin,0);
    return err ? err : gpio_set_direction(pin,GPIO_MODE_OUTPUT);
}
static int pin_num(uint8_t pin) { return pin==EG_BOARD_NO_PIN ? -1 : pin; }

static esp_err_t start(void *context)
{
    lcd_t *m=context;
    const eg_board_lcd_spi_t *b=m->board;
    if (!valid(b) || m->claimed || m->tile || m->active) return ESP_ERR_INVALID_STATE;
    eg_resource_key_t k[9]; size_t n=keys(b,k);
    for (size_t i=0;i<n;++i)
        if (eg_resources_owner(m->resources,k[i])!=EG_RESOURCE_NO_OWNER) return ESP_ERR_INVALID_STATE;
    if (!eg_resources_claim(m->resources,m->owner,k,n)) return ESP_ERR_INVALID_STATE;
    m->claimed=true;
    m->tile=heap_caps_malloc(EG_LCD_SPI_TILE_BYTES,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
    if (!m->tile) return ESP_ERR_NO_MEM;
    m->pins_touched=true;
    esp_err_t err=output(b->pins.reset);
    if (!err && !b->quad) err=output(b->pins.dc);
    if (err) return err;
    delay_ms(20);
    err=gpio_set_level(b->pins.reset,1);
    if (err) return err;
    delay_ms(120);
    spi_bus_config_t bus={.mosi_io_num=b->pins.d0,.miso_io_num=pin_num(b->pins.d1),
        .sclk_io_num=b->pins.sclk,.quadwp_io_num=pin_num(b->pins.d2),.quadhd_io_num=pin_num(b->pins.d3),
        .data4_io_num=-1,.data5_io_num=-1,.data6_io_num=-1,.data7_io_num=-1,
        .max_transfer_sz=EG_LCD_SPI_TILE_BYTES,.flags=b->quad ? SPICOMMON_BUSFLAG_QUAD : 0};
    err=spi_bus_initialize((spi_host_device_t)b->instance,&bus,SPI_DMA_CH_AUTO);
    if (err) return err;
    m->installed=true;
    spi_device_interface_config_t dev={.command_bits=b->quad ? 8 : 0,.address_bits=b->quad ? 24 : 0,
        .mode=0,.clock_speed_hz=(int)b->rate,.spics_io_num=b->pins.cs,.queue_size=1,.flags=SPI_DEVICE_HALFDUPLEX};
    m->registration_attempted=true;
    err=spi_bus_add_device((spi_host_device_t)b->instance,&dev,&m->device);
    if (err || !m->device) return err ? err : ESP_ERR_INVALID_STATE;
    int khz=0;
    err=spi_device_get_actual_freq(m->device,&khz);
    if (err || khz<=0 || (uint32_t)khz>b->rate/1000) return err ? err : ESP_ERR_NOT_SUPPORTED;
    if (!b->quad) {
        err=command(m,0x01,NULL,0,false); if (err) return err;
        delay_ms(150);
    }
    for (unsigned i=0;i<b->init_count;++i) {
        const eg_board_lcd_init_t *s=&b->init[i];
        err=command(m,s->command,s->data,s->length,false);
        if (err) return err;
        delay_ms(s->delay_ms);
    }
    err=command(m,0x11,NULL,0,false); if (err) return err;
    delay_ms(120);
    uint8_t format=b->panel==EG_BOARD_LCD_ST7735 ? 0x05 : 0x55;
    err=command(m,0x3a,&format,1,false);
    if (!err) err=command(m,0x36,&b->madctl,1,false);
    if (!err) err=command(m,b->invert ? 0x21 : 0x20,NULL,0,false);
    if (!err) err=command(m,0x29,NULL,0,false);
    if (!err) { delay_ms(20); m->active=true; }
    return err;
}

static esp_err_t stop(void *context)
{
    lcd_t *m=context;
    if (!m->claimed) return ESP_OK;
    m->active=false;
    if (m->quarantined || (m->registration_attempted && !m->device)) return ESP_ERR_INVALID_STATE;
    esp_err_t err=ESP_OK;
    if (m->pending) { err=finish(m); if (err) return err; }
    /* Assert verified active-low reset before detaching the panel. The
     * profile must provide external safe idle bias; no backlight control. */
    if (m->pins_touched) { err=output(m->board->pins.reset); if (err) return err; }
    if (m->device) {
        err=spi_bus_remove_device(m->device); if (err) return err;
        m->device=NULL; m->registration_attempted=false;
    }
    if (m->installed) {
        err=spi_bus_free((spi_host_device_t)m->board->instance); if (err) return err;
        m->installed=false;
    }
    if (m->pins_touched) {
        if (!m->board->quad) { err=gpio_reset_pin(m->board->pins.dc); if (err) return err; }
        err=gpio_reset_pin(m->board->pins.reset); if (err) return err;
        m->pins_touched=false;
    }
    if (m->tile) { heap_caps_free(m->tile); m->tile=NULL; }
    eg_resource_key_t k[9]; size_t n=keys(m->board,k);
    if (!eg_resources_release(m->resources,m->owner,k,n)) return ESP_ERR_INVALID_STATE;
    m->claimed=false;
    return ESP_OK;
}

static esp_err_t write_pixels(void *context,const eg_display_region_t *r,const void *pixels,size_t bytes)
{
    lcd_t *m=context; const uint8_t *src=pixels;
    if (!m->active || m->pending || m->quarantined || !r || !pixels || !r->width || !r->height ||
        (unsigned)r->x+r->width>m->board->width || (unsigned)r->y+r->height>m->board->height ||
        bytes!=(size_t)r->width*r->height*2u) return ESP_ERR_INVALID_ARG;
    /* Independent addressed tiles: never rely on RAM-write continuation
     * across chip-select gaps, even for panels wider than one tile. */
    const unsigned capacity=EG_LCD_SPI_TILE_BYTES/2;
    for (unsigned y=0;y<r->height;) {
        unsigned rows=r->width<=capacity ? capacity/r->width : 1;
        if (rows>r->height-y) rows=r->height-y;
        for (unsigned x=0;x<r->width;) {
            unsigned cols=r->width-x;
            if (cols>capacity) cols=capacity;
            esp_err_t err=window(m,r->x+x,r->y+y,cols,rows);
            if (!err && !m->board->quad) {
                err=command(m,0x2c,NULL,0,false);
                if (!err) err=gpio_set_level(m->board->pins.dc,1);
            }
            if (err) return err;
            size_t count=(size_t)cols*rows*2;
            const uint8_t *in=src+((size_t)y*r->width+x)*2;
            for (size_t i=0;i<count;i+=2) { m->tile[i]=in[i+1]; m->tile[i+1]=in[i]; }
            err=send(m,0x2c,m->tile,count,true);
            if (err) return err;
            x+=cols;
        }
        y+=rows;
    }
    return ESP_OK;
}

const eg_display_provider_t *eg_lcd_spi_provider(eg_resources_t *resources, uint8_t owner)
{
    const eg_board_lcd_spi_t *b=eg_board_lcd_spi();
    if (!resources || owner>=EG_RESOURCE_OWNER_LIMIT || !valid(b) || lcd.claimed) return NULL;
    lcd=(lcd_t){.board=b,.resources=resources,.owner=owner};
    lcd.provider=(eg_display_provider_t){.start=start,.stop=stop,.write=write_pixels,.context=&lcd,
        .info={b->width,b->height,EG_DISPLAY_RGB565}};
    return &lcd.provider;
}
