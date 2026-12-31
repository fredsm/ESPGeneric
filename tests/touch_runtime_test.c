#include "eg_touch_transform.h"
#include "eg_platform.h"
#include "sdkconfig.h"
#include <assert.h>
#include <string.h>
#if TEST_SPI
#include "eg_touch_spi.h"
#else
#include "eg_touch_i2c.h"
#include "driver/i2c_master.h"
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_SPI|EG_CAP_I2C|EG_CAP_WIFI};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned g){return g<55;}
static unsigned calls,reads;
static bool opened,attached,fail_io;
#if TEST_SPI
static bool release_after;
#else
static bool bad_id,malformed;
#endif
static unsigned frame_kind;
#if TEST_SPI
bool esp_ptr_internal(const void *p){return p!=NULL;}
struct spi_stub_device {spi_transaction_t *pending;};
static struct spi_stub_device dev;
static bool timeout;
esp_err_t spi_bus_initialize(spi_host_device_t h,const spi_bus_config_t *c,spi_dma_chan_t dma){
    assert(h==SPI2_HOST && dma==SPI_DMA_DISABLED && c->sclk_io_num==1 && c->mosi_io_num==2 && c->miso_io_num==3 && !opened);
    calls++;opened=true;return ESP_OK;}
esp_err_t spi_bus_free(spi_host_device_t h){assert(h==SPI2_HOST && opened && !attached);opened=false;return ESP_OK;}
esp_err_t spi_bus_add_device(spi_host_device_t h,const spi_device_interface_config_t *c,spi_device_handle_t *out){
    assert(h==SPI2_HOST && opened && !attached && c->spics_io_num==4 && c->clock_speed_hz==1000000 && !c->mode && !c->flags);
    attached=true;*out=&dev;return ESP_OK;}
esp_err_t spi_bus_remove_device(spi_device_handle_t d){assert(d==&dev && attached && !d->pending);attached=false;return ESP_OK;}
esp_err_t spi_device_get_actual_freq(spi_device_handle_t d,int *freq){assert(d==&dev);*freq=1000;return ESP_OK;}
esp_err_t spi_device_queue_trans(spi_device_handle_t d,spi_transaction_t *t,TickType_t wait){
    assert(d==&dev && attached && !d->pending && !wait && t->length==24 && t->rxlength==24);
    if(fail_io)return ESP_FAIL;
    d->pending=t;reads++;return ESP_OK;}
esp_err_t spi_device_get_trans_result(spi_device_handle_t d,spi_transaction_t **out,TickType_t wait){
    assert(d==&dev && d->pending && wait);
    if(timeout)return ESP_ERR_TIMEOUT;
    spi_transaction_t *t=d->pending;
    const uint8_t *tx=t->tx_buffer;uint8_t *rx=t->rx_buffer;
    uint16_t val=0;
    switch(tx[0]){
    case 0xb0:val=frame_kind==0 || (release_after && reads>=9)?0:1000;break;
    case 0xc0:val=3500;break;
    case 0xd0:val=reads==5?4095:2000;break;
    case 0x90:val=200;break;
    default:assert(false);
    }
    rx[0]=0;rx[1]=(uint8_t)(val>>5);rx[2]=(uint8_t)(val<<3);
    d->pending=NULL;*out=t;return ESP_OK;}
#else
struct i2c_stub_bus {int unused;};struct i2c_stub_device {int unused;};
static struct i2c_stub_bus bus;static struct i2c_stub_device dev;
static unsigned acks;
static bool fail_ack,fail_remove;
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *c,i2c_master_bus_handle_t *out){
    assert(c->i2c_port==0 && c->sda_io_num==1 && c->scl_io_num==2 && !opened);
    calls++;opened=true;*out=&bus;return ESP_OK;}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b){assert(b==&bus && opened && !attached);opened=false;return ESP_OK;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b,const i2c_device_config_t *c,i2c_master_dev_handle_t *out){
    assert(b==&bus && opened && !attached && c->device_address==(TEST_GT?0x5d:0x38));
    attached=true;*out=&dev;return ESP_OK;}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d){assert(d==&dev && attached);if(fail_remove)return ESP_FAIL;attached=false;return ESP_OK;}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,int t){
    assert(TEST_GT && d==&dev && attached && n==3 && w[0]==0x81 && w[1]==0x4e && !w[2] && t==20);
    acks++;return fail_ack?ESP_FAIL:ESP_OK;}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *p,size_t n,int t){
    (void)d;(void)p;(void)n;(void)t;assert(false);return ESP_FAIL;}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,uint8_t *p,size_t m,int t){
    assert(d==&dev && attached && t==20);
    reads++;
    if(fail_io)return ESP_FAIL;
    memset(p,0,m);
    if(TEST_GT){
        assert(n==2 && w[0]==0x81);
        if(w[1]==0x40){assert(m==4);memcpy(p,bad_id?"929":"911",3);return ESP_OK;}
        assert(w[1]==0x4e && m==9);
        p[0]=frame_kind==2?0:0x80u|(malformed?6u:frame_kind);
        p[2]=0xd0;p[3]=7;p[4]=200;p[5]=0;
    }else{
        assert(n==1);
        if(w[0]==0xa3){assert(m==1);p[0]=bad_id?0xff:0x36;return ESP_OK;}
        assert(w[0]==2 && m==5);
        p[0]=malformed?3:frame_kind;p[1]=0x87;p[2]=0xd0;p[3]=0;p[4]=200;
    }
    return ESP_OK;
}
#endif
int main(void){
    const eg_board_touch_t *t=eg_board_touch();
    assert(t && t->width==800 && t->height==480 && t->swap_xy && t->invert_x);
    eg_touch_sample_t v;
#if TEST_GT
    eg_board_touch_t portrait=*t;
    portrait.width=480;portrait.height=800;
    portrait.swap_xy=portrait.invert_x=portrait.invert_y=false;
    portrait.x_min=portrait.y_min=0;portrait.x_max=479;portrait.y_max=799;
    assert(!eg_touch_transform(&portrait,479,799,false,&v) && v.x==479 && v.y==799);
    assert(!eg_touch_transform(&portrait,0,0,false,&v) && !v.x && !v.y);
    assert(eg_touch_transform(&portrait,480,799,false,&v)==ESP_ERR_INVALID_RESPONSE);
    assert(eg_touch_transform(&portrait,479,800,false,&v)==ESP_ERR_INVALID_RESPONSE);
#endif
    assert(!eg_touch_transform(t,100,200,false,&v) && v.x==799 && !v.y && v.pressed);
    assert(!eg_touch_transform(t,3900,3800,false,&v) && !v.x && v.y==479);
    assert(eg_touch_transform(t,99,200,false,&v)==ESP_ERR_INVALID_RESPONSE&&!v.pressed);
    assert(!eg_touch_transform(t,0,4095,true,&v)&&!v.x&&!v.y);
    assert(eg_touch_transform(t,4096,200,true,&v)==ESP_ERR_INVALID_RESPONSE);
    eg_board_touch_t bad=*t;bad.x_max=bad.x_min;
    assert(eg_touch_transform(&bad,100,200,false,&v)==ESP_ERR_INVALID_ARG);
    eg_resources_t r;
    eg_resource_policy_t policy={.gpio=30,.controllers={[EG_RESOURCE_SPI-1]=2,[EG_RESOURCE_I2C-1]=1}};
    eg_resources_init(&r,&policy);
    eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,EG_CAP_SPI|EG_CAP_I2C,EG_CAP_SPI|EG_CAP_I2C,EG_CAP_TOUCH));
    eg_touch_t m={0};
#if TEST_SPI
    const eg_touch_provider_t *p=eg_touch_spi_provider(&r,1);
    eg_resource_key_t key={EG_RESOURCE_SPI,1};
#else
    const eg_touch_provider_t *p=eg_touch_i2c_provider(&r,1);
    eg_resource_key_t key={EG_RESOURCE_I2C,0};
#endif
    assert(p && !calls && !eg_touch_init(&m,p,&caps,NULL));
    assert(eg_resources_claim(&r,2,&key,1));
    assert(eg_touch_start(&m)==ESP_ERR_INVALID_STATE && !calls);
    assert(eg_resources_release(&r,2,&key,1));
#if !TEST_SPI
    bad_id=true;assert(eg_touch_start(&m)==ESP_ERR_INVALID_RESPONSE && !r.count && !opened);
    bad_id=false;
#endif
    assert(!eg_touch_start(&m) && opened && attached && (caps.ready&EG_CAP_TOUCH));
    frame_kind=0;reads=0;
    assert(!eg_touch_poll(&m) && !m.sample.pressed && m.valid);
    frame_kind=1;reads=0;
    assert(!eg_touch_poll(&m) && m.sample.pressed && m.sample.x==799 && m.sample.y==240);
#if TEST_SPI
    assert(reads==10);
    reads=0;release_after=true;
    assert(!eg_touch_poll(&m) && !m.sample.pressed);
    release_after=false;
    timeout=true;
    assert(eg_touch_poll(&m)==ESP_ERR_TIMEOUT && !m.valid && !(caps.ready&EG_CAP_TOUCH));
    assert(eg_touch_stop(&m)==ESP_ERR_TIMEOUT && r.count==5 && opened && attached);
    timeout=false;
    assert(!eg_touch_stop(&m) && !r.count && !opened && !attached);
#else
    if(TEST_GT){
        unsigned before=acks;frame_kind=2;
        assert(!eg_touch_poll(&m) && m.sample.pressed && acks==before);
        frame_kind=0;assert(!eg_touch_poll(&m) && !m.sample.pressed && acks==before+1);
        fail_ack=true;frame_kind=1;
        assert(eg_touch_poll(&m)==ESP_FAIL && !m.valid && !(caps.ready&EG_CAP_TOUCH));
        fail_ack=false;
    }else{
        malformed=true;
        assert(eg_touch_poll(&m)==ESP_ERR_INVALID_RESPONSE && !m.valid && !(caps.ready&EG_CAP_TOUCH));
        malformed=false;
    }
    assert(!eg_touch_stop(&m) && !r.count && !opened && !attached);
#endif
    assert(!eg_touch_start(&m));
    fail_io=true;
    assert(eg_touch_poll(&m)==ESP_FAIL && !m.valid && !m.sample.pressed);
    fail_io=false;
#if !TEST_SPI
    fail_remove=true;
    assert(eg_touch_stop(&m)==ESP_FAIL && r.count && opened && attached);
    assert(eg_touch_stop(&m)==ESP_FAIL && r.count);
#else
    assert(!eg_touch_stop(&m) && !r.count);
#endif
    return 0;
}
