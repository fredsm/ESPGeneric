#include <assert.h>
#include "sdkconfig.h"
#include "eg_sht31.h"
#include "eg_bme280.h"
#include "eg_bh1750.h"
#include "driver/i2c_master.h"

#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_SPI|EG_CAP_UART|EG_CAP_WIFI};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned pin){return pin<55;}

struct i2c_stub_bus {bool open;};
struct i2c_stub_device {bool open;unsigned address;};
static struct i2c_stub_bus bus;
static struct i2c_stub_device devs[128];
static unsigned writes,reads,clients,legacy_reads,sht_starts,bme_starts,bh_starts;
static bool bad_crc,heater,bad_id,busy,bad_trim,invalid_bme,bad_config,saturated,zero_lux,fail_remove,fail_transfer;
static uint16_t hraw=30000;
static uint8_t crc16(const uint8_t *b)
{
    uint8_t c=0xff;
    for(unsigned i=0;i<2;++i){c^=b[i];for(unsigned j=0;j<8;++j)c=(uint8_t)((c&0x80)?((unsigned)c<<1)^0x31:(unsigned)c<<1);}
    return c;
}
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *cfg,i2c_master_bus_handle_t *out)
{assert(!bus.open&&cfg->i2c_port==0&&!cfg->flags.enable_internal_pullup);bus.open=true;*out=&bus;return ESP_OK;}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b)
{assert(b==&bus&&bus.open&&!clients);bus.open=false;return ESP_OK;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b,const i2c_device_config_t *cfg,i2c_master_dev_handle_t *out)
{assert(b==&bus&&bus.open&&cfg->scl_speed_hz==100000);unsigned a=cfg->device_address;assert(a<128&&!devs[a].open);devs[a]=(struct i2c_stub_device){true,a};*out=&devs[a];++clients;return ESP_OK;}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d)
{assert(d->open);if(fail_remove)return ESP_FAIL;d->open=false;--clients;return ESP_OK;}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,int timeout)
{
    assert(d->open&&timeout==20);++writes;if(fail_transfer)return ESP_FAIL;
    switch(d->address){
    case 0x44:assert(n==2&&w[0]==0x24&&w[1]==0);++sht_starts;break;
    case 0x76:assert(n==2);if(w[0]==0xf4){assert(w[1]==0x25);++bme_starts;}
        else assert((w[0]==0xf2&&w[1]==1)||(w[0]==0xf5&&w[1]==0));
        break;
    case 0x23:assert(n==1);if(w[0]==0x20)++bh_starts;else assert(w[0]==1||w[0]==0x42||w[0]==0x65||w[0]==0);break;
    default:assert(0);
    }
    return ESP_OK;
}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *r,size_t n,int timeout)
{
    assert(d->open&&timeout==20);++reads;if(fail_transfer)return ESP_FAIL;
    if(d->address==0x44){assert(n==6);r[0]=0x66;r[1]=0x66;r[2]=crc16(r);
        r[3]=0x80;r[4]=0;r[5]=crc16(r+3);if(bad_crc)r[5]^=1;}
    else if(d->address==0x23){assert(n==2);r[0]=saturated?255:0;r[1]=saturated?255:zero_lux?0:120;}
    else {assert(d->address==0x40&&n==1);r[0]=42;++legacy_reads;}
    return ESP_OK;
}
static void put16(uint8_t *r,int v){uint16_t u=(uint16_t)v;r[0]=(uint8_t)u;r[1]=(uint8_t)(u>>8);}
static void put20(uint8_t *r,uint32_t v){r[0]=(uint8_t)(v>>12);r[1]=(uint8_t)(v>>4);r[2]=(uint8_t)(v<<4);}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t wn,uint8_t *r,size_t rn,int timeout)
{
    assert(d->open&&timeout==20);++reads;if(fail_transfer)return ESP_FAIL;
    if(d->address==0x44){assert(wn==2&&w[0]==0xf3&&w[1]==0x2d&&rn==3);r[0]=heater?0x20:0;r[1]=0;r[2]=crc16(r);if(bad_crc)r[2]^=1;return ESP_OK;}
    assert(d->address==0x76&&wn==1);
    switch(w[0]){
    case 0xd0:assert(rn==1);r[0]=bad_id?0x58:0x60;break;
    case 0xf2:assert(rn==3);r[0]=bad_config?0:1;r[1]=busy?8:0;r[2]=0x24;break;
    case 0xf3:assert(rn==1);r[0]=busy?8:0;break;
    case 0xf4:assert(rn==1);r[0]=0;break;
    case 0x88:{
        static const int cal[]={27504,26435,-1000,36477,-10685,3024,2855,140,-7,15500,-14600,6000};
        assert(rn==26);for(unsigned i=0;i<12;++i)put16(r+2*i,bad_trim?0:cal[i]);r[24]=0;r[25]=75;break;}
    case 0xe1:assert(rn==7);put16(r,362);r[2]=0;r[3]=20;r[4]=0x25;r[5]=3;r[6]=30;break;
    case 0xf7:assert(rn==8);put20(r,invalid_bme?0:415148);put20(r+3,519888);r[6]=(uint8_t)(hraw>>8);r[7]=(uint8_t)hraw;break;
    default:assert(0);
    }
    return ESP_OK;
}
static int32_t measure(eg_peripheral_session_t *s,eg_measure_kind_t k,uint64_t start,uint64_t delay)
{
    eg_peripheral_reading_t r;
    assert(!eg_peripheral_read(s,k,start,&r)&&!r.valid&&r.next_due_us==start+delay);
    unsigned calls=reads+writes;
    assert(!eg_peripheral_read(s,k,start+delay-1,&r)&&!r.valid&&r.next_due_us==start+delay&&reads+writes==calls);
    assert(!eg_peripheral_read(s,k,start+delay,&r)&&r.valid&&r.sampled_us==start+delay);
    return r.value;
}
int main(void)
{
    assert(!eg_board_init());
    eg_resources_t resources;eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask,.controllers={[EG_RESOURCE_I2C-1]=1}};
    eg_resources_init(&resources,&policy);
    eg_capabilities_t caps;assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS));
    const eg_peripheral_provider_t providers[]={EG_SHT31_PROVIDER,EG_BME280_PROVIDER,EG_BH1750_PROVIDER};
    eg_peripherals_t m={0};assert(!eg_peripherals_init(&m,providers,3,&caps,NULL));
    assert(eg_peripherals_count(&m)==3&&!bus.open&&!writes&&!reads);
    eg_i2c_bus_t parent={0};assert(!eg_i2c_bus_open(&parent,&resources,7,"sensor-bus")&&resources.count==3);
    eg_i2c_device_t legacy={0};assert(!eg_i2c_device_open(&legacy,&parent,8,"legacy","i2c"));
    eg_sht31_t sht={.io.bus=&parent};eg_bme280_t bme={.io.bus=&parent};eg_bh1750_t bh={.io.bus=&parent};
    eg_peripheral_session_t a={0},b={0},c={0};eg_peripheral_reading_t r;uint8_t v;
    bad_crc=true;assert(eg_peripheral_open(&m,&a,"sht31",16,&sht)==ESP_ERR_INVALID_RESPONSE&&clients==1);bad_crc=false;
    heater=true;assert(eg_peripheral_open(&m,&a,"sht31",16,&sht)==ESP_ERR_INVALID_STATE&&clients==1);heater=false;
    bad_id=true;assert(eg_peripheral_open(&m,&b,"bme280",17,&bme)==ESP_ERR_INVALID_RESPONSE&&clients==1);bad_id=false;
    bad_trim=true;assert(eg_peripheral_open(&m,&b,"bme280",17,&bme)==ESP_ERR_INVALID_RESPONSE&&clients==1);bad_trim=false;
    busy=true;assert(eg_peripheral_open(&m,&b,"bme280",17,&bme)==ESP_ERR_INVALID_STATE&&clients==1);busy=false;
    assert(!eg_peripheral_open(&m,&a,"sht31",16,&sht)&&!eg_peripheral_open(&m,&b,"bme280",17,&bme)&&
           !eg_peripheral_open(&m,&c,"bh1750",18,&bh)&&clients==4&&resources.count==3);
    assert(eg_i2c_bus_close(&parent)==ESP_ERR_INVALID_STATE);
    assert(!eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,100,&r)&&r.next_due_us==40100&&!r.valid);
    assert(!eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,100,&r)&&r.next_due_us==35100&&!r.valid);
    assert(!eg_peripheral_read(&c,EG_MEASURE_LIGHT_MLUX,100,&r)&&r.next_due_us==205100&&!r.valid);
    assert(!eg_i2c_read(&legacy,&v,1,20)&&v==42&&legacy_reads==1);
    assert(eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,99,&r)==ESP_ERR_INVALID_ARG&&!r.valid);
    assert(eg_peripheral_read(&a,EG_MEASURE_HUMIDITY_MPCT,101,&r)==ESP_ERR_INVALID_ARG&&!r.valid);
    assert(!eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,40100,&r)&&r.valid&&r.value==25000);
    assert(!eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,35100,&r)&&r.valid&&r.value>=100650&&r.value<=100660);
    assert(!eg_peripheral_read(&c,EG_MEASURE_LIGHT_MLUX,205100,&r)&&r.valid&&r.value==100000);
    assert(measure(&a,EG_MEASURE_HUMIDITY_MPCT,300000,40000)==50001);
    assert(measure(&b,EG_MEASURE_TEMPERATURE_MC,300000,35000)==25080);
    assert(measure(&b,EG_MEASURE_HUMIDITY_MPCT,400000,35000)==50724);
    hraw=0;assert(measure(&b,EG_MEASURE_HUMIDITY_MPCT,450000,35000)==0);
    hraw=0x8000;assert(measure(&b,EG_MEASURE_HUMIDITY_MPCT,500000,35000)>0);
    zero_lux=true;assert(measure(&c,EG_MEASURE_LIGHT_MLUX,500000,205000)==0);zero_lux=false;
    assert(!eg_peripheral_read(&a,EG_MEASURE_HUMIDITY_MPCT,500000,&r));bad_crc=true;
    assert(eg_peripheral_read(&a,EG_MEASURE_HUMIDITY_MPCT,540000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);bad_crc=false;
    assert(!eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,550000,&r));invalid_bme=true;
    assert(eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,585000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);invalid_bme=false;
    assert(!eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,600000,&r));bad_config=true;
    assert(eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,635000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);bad_config=false;
    assert(!eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,650000,&r));busy=true;
    assert(eg_peripheral_read(&b,EG_MEASURE_PRESSURE_PA,685000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);busy=false;
    assert(!eg_peripheral_read(&c,EG_MEASURE_LIGHT_MLUX,800000,&r));saturated=true;
    assert(eg_peripheral_read(&c,EG_MEASURE_LIGHT_MLUX,1005000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);saturated=false;
    assert(!eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,1000000,&r));
    assert(eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,2000001,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);
    assert(eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,UINT64_MAX-100,&r)==ESP_ERR_INVALID_ARG);
    fail_transfer=true;assert(eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,2100000,&r)==ESP_FAIL&&!r.valid);fail_transfer=false;
    assert(!eg_peripheral_read(&a,EG_MEASURE_TEMPERATURE_MC,2200000,&r));
    assert(!eg_peripheral_close(&a)&&clients==3);
    assert(!eg_peripheral_close(&b)&&!eg_peripheral_close(&c)&&clients==1&&bus.open&&resources.count==3);
    assert(!eg_i2c_read(&legacy,&v,1,20)&&legacy_reads==2);
    assert(!eg_peripheral_open(&m,&a,"sht31",16,&sht));fail_remove=true;
    assert(eg_peripheral_close(&a)==ESP_FAIL&&eg_peripherals_availability(&m,"sht31")==EG_PERIPHERAL_QUARANTINED);
    assert(eg_i2c_read(&legacy,&v,1,20)==ESP_ERR_INVALID_STATE&&resources.count==3);
    fail_remove=false;assert(!eg_i2c_device_close(&legacy));assert(eg_i2c_bus_close(&parent)==ESP_ERR_INVALID_STATE);
    assert(!eg_peripherals_quiescent(&m)&&eg_peripherals_shutdown(&m)==ESP_ERR_INVALID_STATE);
    return 0;
}
