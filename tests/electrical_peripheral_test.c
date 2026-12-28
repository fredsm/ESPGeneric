#include <assert.h>
#include "sdkconfig.h"
#include "eg_ina219.h"
#include "eg_mcp23017.h"
#include "eg_ds18b20.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_WIFI};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned pin){return pin<55;}
struct i2c_stub_bus {bool open;};
struct i2c_stub_device {bool open;unsigned address;};
static struct i2c_stub_bus bus;
static struct i2c_stub_device devs[128];
static unsigned calls,clients,writes;
static uint16_t ina[8]={0x399f,1000,(3000<<3)|2};
static uint8_t mcp[22]={255,255};
static bool fail_idle,fail_dir;
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *cfg,i2c_master_bus_handle_t *out)
{assert(!bus.open&&cfg->i2c_port==0);bus.open=true;*out=&bus;return ESP_OK;}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b)
{assert(b==&bus&&bus.open&&!clients);bus.open=false;return ESP_OK;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b,const i2c_device_config_t *cfg,i2c_master_dev_handle_t *out)
{assert(b==&bus&&bus.open&&cfg->scl_speed_hz==100000);unsigned a=cfg->device_address;assert(a<128&&!devs[a].open);devs[a]=(struct i2c_stub_device){true,a};*out=&devs[a];++clients;return ESP_OK;}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d)
{assert(d->open);d->open=false;--clients;return ESP_OK;}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,int timeout)
{
    assert(d->open&&timeout==20&&n==3);++calls;++writes;
    if(d->address==65){assert(!w[0]);uint16_t v=(uint16_t)(w[1]<<8|w[2]);assert(v==0x3998||v==0x399b);if(v==0x3998&&fail_idle)return ESP_FAIL;ina[0]=v;}
    else {assert(d->address==32&&(w[0]==0||w[0]==20));if(fail_dir&&w[0]==0)return ESP_FAIL;
        if(w[0]==0 && !(w[2]&2))assert(mcp[21]&2); /* safe initial high before port B output */
        memcpy(mcp+w[0],w+1,2);}
    return ESP_OK;
}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *r,size_t n,int timeout)
{assert(d->open&&timeout==20&&d->address==64&&n==1);++calls;r[0]=42;return ESP_OK;}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t wn,uint8_t *r,size_t rn,int timeout)
{
    assert(d->open&&timeout==20&&wn==1&&rn==2);++calls;
    if(d->address==65){assert(w[0]<8);uint16_t v=ina[w[0]];r[0]=(uint8_t)(v>>8);r[1]=(uint8_t)v;}
    else {assert(d->address==32&&w[0]<=20);memcpy(r,mcp+w[0],2);}
    return ESP_OK;
}
static int64_t clock_us,low_at,release_at,locked_at;
static unsigned low_width,head,tail,tx_bits,tx_count;
static uint8_t bits[1024],tx[128],tx_byte;
static bool low,present=true,stuck,read_value;
static gpio_mode_t mode;
int64_t esp_timer_get_time(void){return clock_us;}
void esp_rom_delay_us(uint32_t us){clock_us+=us;}
void portENTER_CRITICAL(portMUX_TYPE *lock){assert(!lock->locked);lock->locked=1;locked_at=clock_us;}
void portEXIT_CRITICAL(portMUX_TYPE *lock){assert(lock->locked&&clock_us-locked_at<=80);lock->locked=0;}
esp_err_t gpio_config(const gpio_config_t *c)
{assert(c->pin_bit_mask==(UINT64_C(1)<<3)&&!c->pull_up_en&&!c->pull_down_en);assert(c->mode==GPIO_MODE_DISABLE||c->mode==GPIO_MODE_INPUT_OUTPUT_OD);mode=c->mode;return ESP_OK;}
esp_err_t gpio_set_level(gpio_num_t p,uint32_t level)
{
    assert(p==3&&level<=1);
    if(!level){assert(mode==GPIO_MODE_INPUT_OUTPUT_OD&&!low);low=true;low_at=clock_us;}
    else if(low){
        low=false;low_width=(unsigned)(clock_us-low_at);release_at=clock_us;
        if(low_width==3){assert(head<tail);read_value=bits[head++]!=0;}
        else if(low_width==5||low_width==60){
            if(low_width==5)tx_byte|=(uint8_t)(1u<<tx_bits);
            if(++tx_bits==8){assert(tx_count<sizeof(tx));tx[tx_count++]=tx_byte;tx_bits=0;tx_byte=0;}
        } else {assert(low_width==500);assert(!tx_bits);}
    }return ESP_OK;
}
int gpio_get_level(gpio_num_t p)
{
    assert(p==3);if(low||stuck)return 0;
    if(low_width==500&&clock_us-release_at<300)return !present;
    if(low_width==3&&clock_us-release_at<=15)return read_value;
    return 1;
}
static void bit(bool v){assert(tail<sizeof(bits));bits[tail++]=v;}
static void bytes(const uint8_t *v,size_t n){for(size_t i=0;i<n;++i)for(unsigned b=0;b<8;++b)bit((v[i]>>b)&1);}
static void pending(eg_peripheral_session_t *s,eg_measure_kind_t k,uint64_t now,uint64_t delay)
{
    eg_peripheral_reading_t r;assert(!eg_peripheral_read(s,k,now,&r)&&!r.valid&&r.next_due_us==now+delay);
    unsigned before=calls;int64_t time=clock_us;
    assert(!eg_peripheral_read(s,k,now+delay-1,&r)&&!r.valid&&calls==before&&clock_us==time);
}
static int32_t value(eg_peripheral_session_t *s,eg_measure_kind_t k,uint64_t now)
{eg_peripheral_reading_t r;assert(!eg_peripheral_read(s,k,now,&r)&&r.valid&&!r.vector&&r.sampled_us==now);return r.value;}
int main(void)
{
    assert(!eg_board_init());
    eg_resources_t resources;eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask,.controllers={[EG_RESOURCE_I2C-1]=1}};
    eg_resources_init(&resources,&policy);
    eg_capabilities_t caps;assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS));
    const eg_peripheral_provider_t providers[]={EG_INA219_PROVIDER,EG_MCP23017_PROVIDER,EG_DS18B20_PROVIDER};
    eg_peripherals_t m={0};assert(!eg_peripherals_init(&m,providers,3,&caps,NULL)&&!calls&&!bus.open&&!clock_us);
    eg_i2c_bus_t parent={0};assert(!eg_i2c_bus_open(&parent,&resources,7,"sensor-bus"));
    eg_i2c_device_t legacy={0};assert(!eg_i2c_device_open(&legacy,&parent,8,"legacy","i2c"));
    eg_ina219_t i={.io.bus=&parent};eg_mcp23017_t x={.io.bus=&parent};eg_ds18b20_t d={.resources=&resources};
    eg_peripheral_session_t a={0},b={0},c={0};eg_peripheral_reading_t r;bool level;uint8_t v;
    assert(!eg_peripheral_open(&m,&a,"ina219",16,&i)&&ina[0]==0x3998);
    unsigned before=writes;assert(!eg_peripheral_open(&m,&b,"mcp23017",17,&x)&&before==writes);
    assert(!eg_mcp23017_claim(&x,18,0,false));mcp[18]=1;
    assert(!eg_mcp23017_read(&x,18,0,&level)&&level);
    assert(eg_mcp23017_read(&x,19,0,&level)==ESP_ERR_INVALID_STATE&&!level);
    assert(eg_mcp23017_claim(&x,19,0,false)==ESP_ERR_INVALID_STATE);
    assert(eg_mcp23017_claim(&x,19,2,true)==ESP_ERR_NOT_SUPPORTED);
    assert(!eg_mcp23017_claim(&x,19,9,true)&&mcp[21]==2&&mcp[1]==253);
    assert(!eg_mcp23017_claim(&x,20,1,true)&&mcp[0]==253);
    assert(eg_mcp23017_write(&x,18,9,false)==ESP_ERR_INVALID_STATE);
    assert(!eg_mcp23017_write(&x,20,1,true)&&mcp[20]==2&&mcp[21]==2);
    assert(!eg_mcp23017_release(&x,19,9)&&mcp[1]==255);
    pending(&a,EG_MEASURE_CURRENT_MA,100,25000);assert(value(&a,EG_MEASURE_CURRENT_MA,25100)==100&&ina[0]==0x3998);
    ina[1]=(uint16_t)-1000;pending(&a,EG_MEASURE_POWER_MW,30000,25000);assert(value(&a,EG_MEASURE_POWER_MW,55000)==-1200);
    pending(&a,EG_MEASURE_VOLTAGE_MV,60000,25000);assert(value(&a,EG_MEASURE_VOLTAGE_MV,85000)==12000);
    pending(&a,EG_MEASURE_VOLTAGE_MV,90000,25000);ina[2]|=1;
    assert(eg_peripheral_read(&a,EG_MEASURE_VOLTAGE_MV,115000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid&&ina[0]==0x3998);ina[2]&=(uint16_t)~1u;
    assert(!eg_i2c_read(&legacy,&v,1,20)&&v==42);
    uint8_t rom[8]={0x28,1,2,3,4,5,6,0};rom[7]=eg_onewire_crc8(rom,7);
    const uint8_t known[]={0x50,0x05,0x4b,0x46,0x7f,0xff,0x0c,0x10};assert(eg_onewire_crc8(known,8)==0x1c);
    bytes(rom,8);bit(false);
    assert(eg_peripheral_open(&m,&c,"ds18b20",21,&d)==ESP_ERR_NOT_SUPPORTED&&mode==GPIO_MODE_DISABLE);
    bytes(rom,8);bit(true);
    assert(!eg_peripheral_open(&m,&c,"ds18b20",21,&d)&&mode==GPIO_MODE_INPUT_OUTPUT_OD);
    assert(tx[0]==0x33&&tx[1]==0x55&&tx[10]==0xb4);
    bit(false);pending(&c,EG_MEASURE_TEMPERATURE_MC,200000,800000);
    uint8_t data[9]={0x91,1,0,0,0x7f,0xff,0x0c,0x10,0};data[8]=eg_onewire_crc8(data,8);
    bit(true);bytes(data,9);assert(value(&c,EG_MEASURE_TEMPERATURE_MC,1000000)==25063);
    bit(false);pending(&c,EG_MEASURE_TEMPERATURE_MC,1100000,800000);
    data[8]^=1;bit(true);bytes(data,9);
    assert(eg_peripheral_read(&c,EG_MEASURE_TEMPERATURE_MC,1900000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);
    assert(head==tail&&!eg_peripheral_close(&c)&&mode==GPIO_MODE_DISABLE);
    present=false;
    assert(eg_peripheral_open(&m,&c,"ds18b20",21,&d)==ESP_ERR_NOT_FOUND&&mode==GPIO_MODE_DISABLE);
    present=true;bytes(rom,8);bit(true);
    assert(!eg_peripheral_open(&m,&c,"ds18b20",21,&d));
    bit(false);pending(&c,EG_MEASURE_TEMPERATURE_MC,2000000,800000);
    data[0]=0x5e;data[1]=0xff;data[8]=eg_onewire_crc8(data,8);
    bit(true);bytes(data,9);assert(value(&c,EG_MEASURE_TEMPERATURE_MC,2800000)==-10125);
    bit(false);pending(&c,EG_MEASURE_TEMPERATURE_MC,2900000,800000);
    assert(eg_peripheral_read(&c,EG_MEASURE_TEMPERATURE_MC,3900001,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);
    assert(!eg_peripheral_close(&c)&&head==tail&&mode==GPIO_MODE_DISABLE);
    assert(!eg_peripheral_close(&b)&&mcp[0]==255&&mcp[1]==255);
    pending(&a,EG_MEASURE_VOLTAGE_MV,2000000,25000);
    assert(!eg_peripheral_close(&a)&&ina[0]==0x3998&&clients==1);
    assert(!eg_peripherals_shutdown(&m)&&!eg_i2c_device_close(&legacy)&&!eg_i2c_bus_close(&parent)&&!resources.count);
    /* Uncertain cleanup retains the device, not a falsely idle catalog entry. */
    assert(!eg_peripherals_init(&m,providers,3,&caps,NULL));
    assert(!eg_i2c_bus_open(&parent,&resources,7,"sensor-bus"));
    assert(!eg_peripheral_open(&m,&a,"ina219",16,&i));
    assert(!eg_peripheral_open(&m,&b,"mcp23017",17,&x));
    assert(!eg_mcp23017_claim(&x,20,1,true));
    fail_dir=true;
    assert(eg_peripheral_close(&b)==ESP_FAIL&&eg_peripherals_availability(&m,"mcp23017")==EG_PERIPHERAL_QUARANTINED);
    fail_dir=false;
    pending(&a,EG_MEASURE_VOLTAGE_MV,4000000,25000);fail_idle=true;
    assert(eg_peripheral_close(&a)==ESP_FAIL&&eg_peripherals_availability(&m,"ina219")==EG_PERIPHERAL_QUARANTINED);
    assert(eg_peripherals_shutdown(&m)==ESP_ERR_INVALID_STATE&&eg_i2c_bus_close(&parent)==ESP_ERR_INVALID_STATE);
    return 0;
}
