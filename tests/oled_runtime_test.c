#include "eg_oled.h"
#include "eg_platform.h"
#include "driver/i2c_master.h"
#include "sdkconfig.h"
#include <assert.h>
#include <string.h>
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,.capabilities=EG_CAP_WIFI|EG_CAP_I2C};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned g){return g<55;}
struct i2c_stub_bus {bool open;};
struct i2c_stub_device {bool open;};
static struct i2c_stub_bus bus;
static struct i2c_stub_device dev;
static unsigned calls, data_calls, x0,x1,p0;
static bool fail_data,fail_off,fail_add;
static uint8_t ram[1024];
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *c,i2c_master_bus_handle_t *o){
    assert(c->i2c_port==0&&c->sda_io_num==1&&c->scl_io_num==2&&!bus.open);calls++;bus.open=true;*o=&bus;return ESP_OK;}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b){assert(b==&bus&&bus.open&&!dev.open);bus.open=false;return ESP_OK;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b,const i2c_device_config_t *c,i2c_master_dev_handle_t *o){
    assert(b==&bus&&bus.open&&!dev.open&&c->device_address==0x3c);
    if(fail_add)return ESP_FAIL;
    dev.open=true;*o=&dev;return ESP_OK;}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d){assert(d==&dev&&dev.open);dev.open=false;return ESP_OK;}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,int timeout){
    assert(d==&dev&&dev.open&&timeout==100&&n<=129&&n>=2);
    if(w[0]==0){
        if(w[1]==0x21){assert(n==7&&w[4]==0x22&&w[5]==w[6]);x0=w[2];x1=w[3];p0=w[5];}
        if(w[1]==0xae&&n==4&&fail_off)return ESP_FAIL;
    }else{
        assert(w[0]==0x40&&x1>=x0&&x1<128&&p0<8&&n==x1-x0+2);
        if(fail_data)return ESP_FAIL;
        memcpy(ram+p0*128+x0,w+1,n-1);data_calls++;
    }
    return ESP_OK;
}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *p,size_t n,int t)
{(void)d;(void)p;(void)n;(void)t;assert(false);return ESP_FAIL;}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,uint8_t *p,size_t m,int t)
{(void)d;(void)w;(void)n;(void)p;(void)m;(void)t;assert(false);return ESP_FAIL;}
int main(void){
    eg_resources_t resources;eg_resource_policy_t policy={.gpio=6,.controllers={[EG_RESOURCE_I2C-1]=1}};
    eg_resources_init(&resources,&policy);eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,EG_CAP_I2C,EG_CAP_I2C,EG_CAP_DISPLAY|EG_CAP_I2C));
    eg_display_t display={0};const eg_display_provider_t *p=eg_oled_provider(&resources,1);
    assert(p&&p->info.width==128&&p->info.height==64&&!calls);
    assert(!eg_display_init(&display,p,&caps,NULL));
    eg_resource_key_t key={EG_RESOURCE_I2C,0};assert(eg_resources_claim(&resources,2,&key,1));
    assert(eg_display_start(&display)==ESP_ERR_INVALID_STATE&&!calls);
    assert(eg_resources_release(&resources,2,&key,1));
    fail_add=true;assert(eg_display_start(&display)==ESP_FAIL&&!bus.open&&!resources.count);fail_add=false;
    memset(ram,0xff,sizeof(ram));assert(!eg_display_start(&display)&&resources.count==3&&data_calls==8);
    for(unsigned k=0;k<sizeof(ram);k++)assert(ram[k]==0);
    eg_display_region_t r={7,7,2,2};const uint8_t pix[]={0xc0,0x80};
    assert(!eg_display_write(&display,&r,pix,2)&&data_calls==10);
    assert(ram[7]==0x80&&ram[8]==0x80&&ram[128+7]==1&&ram[128+8]==0);
    r=(eg_display_region_t){7,8,1,1};uint8_t zero=0;
    assert(!eg_display_write(&display,&r,&zero,1)&&ram[7]==0x80&&ram[128+7]==0);
    fail_data=true;assert(eg_display_write(&display,&r,&zero,1)==ESP_FAIL&&display.state==EG_DISPLAY_FAULT);
    fail_off=true;assert(eg_display_stop(&display)==ESP_FAIL&&resources.count==3&&bus.open&&dev.open);
    fail_data=fail_off=false;
    assert(!eg_display_stop(&display)&&!resources.count&&!bus.open&&!dev.open);
    assert(!eg_display_start(&display)&&!eg_display_stop(&display));
    return 0;
}
