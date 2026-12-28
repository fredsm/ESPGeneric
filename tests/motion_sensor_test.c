#include <assert.h>
#include "sdkconfig.h"
#include "eg_lis3dh.h"
#include "eg_mpu6050.h"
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
static unsigned calls,clients,legacy_reads,lis_wakes,mpu_wakes,lis_stops,mpu_stops;
static uint8_t lis[128],mpu[128];
static bool bad_lis_id,bad_mpu_id,not_ready,bad_cfg,clip,fail_data,fail_stop,fail_remove;
static int32_t lis_counts[3]={250,-125,0},accel[3]={16384,-8192,0},gyro[3]={131,-262,0};
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *cfg,i2c_master_bus_handle_t *out)
{assert(!bus.open&&cfg->i2c_port==0);bus.open=true;*out=&bus;return ESP_OK;}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b)
{assert(b==&bus&&bus.open&&!clients);bus.open=false;return ESP_OK;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b,const i2c_device_config_t *cfg,i2c_master_dev_handle_t *out)
{assert(b==&bus&&bus.open&&cfg->scl_speed_hz==100000);unsigned a=cfg->device_address;assert(a<128&&!devs[a].open);devs[a]=(struct i2c_stub_device){true,a};*out=&devs[a];++clients;return ESP_OK;}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d)
{assert(d->open);if(fail_remove)return ESP_FAIL;d->open=false;--clients;return ESP_OK;}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,int timeout)
{
    assert(d->open&&timeout==20&&n==2);++calls;
    uint8_t reg=w[0],value=w[1];assert(reg<128);
    if(d->address==0x18){
        if(reg==0x20){if(value==0x57)++lis_wakes;else {assert(value==0x07);++lis_stops;if(fail_stop)return ESP_FAIL;}}
        else assert(reg>=0x21&&reg<=0x25&&value==(reg==0x23?0x80:0));
        lis[reg]=value;
    }else{
        assert(d->address==0x68);if(reg==0x6b){if(value==1)++mpu_wakes;else {assert(value==0x40);++mpu_stops;if(fail_stop)return ESP_FAIL;}}
        mpu[reg]=value;
    }
    return ESP_OK;
}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *r,size_t n,int timeout)
{assert(d->open&&timeout==20&&d->address==0x40&&n==1);++calls;++legacy_reads;r[0]=42;return ESP_OK;}
static void put16(uint8_t *r,int32_t v,bool little)
{uint16_t u=(uint16_t)v;r[little?0:1]=(uint8_t)u;r[little?1:0]=(uint8_t)(u>>8);}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t wn,uint8_t *r,size_t rn,int timeout)
{
    assert(d->open&&timeout==20&&wn==1);++calls;
    if(d->address==0x18){
        uint8_t reg=w[0]&0x7f;
        if(reg==0x0f){assert(rn==1);r[0]=bad_lis_id?0:0x33;}
        else if(reg==0x27){assert(rn==1);r[0]=not_ready?0:8;}
        else if(reg==0x28){
            assert(rn==6&&w[0]==0xa8);if(fail_data)return ESP_FAIL;
            for(unsigned i=0;i<3;++i)put16(r+2*i,(clip&&i==2?-512:lis_counts[i])*64,true);
        }else{
            assert(reg+rn<=128);memcpy(r,lis+reg,rn);
            if(bad_cfg&&reg==0x20&&rn==4)r[3]=0;
        }
    }else{
        assert(d->address==0x68);
        uint8_t reg=w[0];
        if(reg==0x75){assert(rn==1);r[0]=bad_mpu_id?0:0x68;}
        else if(reg==0x3b){
            assert(rn==14&&mpu[0x6b]==1);if(fail_data)return ESP_FAIL;
            for(unsigned i=0;i<3;++i){put16(r+2*i,clip&&i==0?32767:accel[i],false);put16(r+8+2*i,gyro[i],false);}
            r[6]=r[7]=0;
        }else{
            assert(reg+rn<=128);memcpy(r,mpu+reg,rn);
            if(bad_cfg&&reg==0x19&&rn==4)r[2]=8;
        }
    }
    return ESP_OK;
}
static void begin(eg_peripheral_session_t *s,eg_measure_kind_t k,uint64_t now,uint64_t delay)
{
    eg_peripheral_reading_t r;
    assert(!eg_peripheral_read(s,k,now,&r)&&!r.valid&&!r.vector&&r.next_due_us==now+delay);
    unsigned before=calls;
    assert(!eg_peripheral_read(s,k,now+delay-1,&r)&&!r.valid&&r.next_due_us==now+delay&&calls==before);
}
static eg_peripheral_reading_t finish(eg_peripheral_session_t *s,eg_measure_kind_t k,uint64_t now)
{
    eg_peripheral_reading_t r;
    assert(!eg_peripheral_read(s,k,now,&r)&&r.valid&&r.vector&&r.kind==k&&r.sampled_us==now);
    return r;
}
static unsigned bad_shape;
static esp_err_t malformed(void *ctx,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *r)
{
    (void)ctx;(void)kind;(void)now;r->valid=true;r->vector=bad_shape!=0;r->axes[0]=0;r->axes[1]=bad_shape?16001:0;r->axes[2]=0;return ESP_OK;
}
int main(void)
{
    assert(!eg_board_init());
    eg_resources_t resources;eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask,.controllers={[EG_RESOURCE_I2C-1]=1}};
    eg_resources_init(&resources,&policy);
    eg_capabilities_t caps;assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS));
    const eg_peripheral_provider_t providers[]={EG_LIS3DH_PROVIDER,EG_MPU6050_PROVIDER};
    eg_peripherals_t m={0};assert(!eg_peripherals_init(&m,providers,2,&caps,NULL)&&!calls&&!bus.open);
    assert(eg_peripherals_count(&m)==5&&eg_peripherals_availability(&m,"sht31")==EG_PERIPHERAL_MISSING_PROVIDER);
    eg_i2c_bus_t parent={0};assert(!eg_i2c_bus_open(&parent,&resources,7,"sensor-bus")&&resources.count==3);
    eg_i2c_device_t legacy={0};assert(!eg_i2c_device_open(&legacy,&parent,8,"legacy","i2c"));
    eg_lis3dh_t l={.motion.io.bus=&parent};eg_mpu6050_t imu={.motion.io.bus=&parent};
    eg_peripheral_session_t a={0},b={0};eg_peripheral_reading_t r;uint8_t v;
    bad_lis_id=true;assert(eg_peripheral_open(&m,&a,"lis3dh",16,&l)==ESP_ERR_INVALID_RESPONSE&&clients==1&&!lis_stops);bad_lis_id=false;
    bad_mpu_id=true;assert(eg_peripheral_open(&m,&b,"mpu6050",17,&imu)==ESP_ERR_INVALID_RESPONSE&&clients==1&&!mpu_stops);bad_mpu_id=false;
    assert(!eg_peripheral_open(&m,&a,"lis3dh",16,&l)&&!eg_peripheral_open(&m,&b,"mpu6050",17,&imu));
    assert(clients==3&&resources.count==3&&lis[0x20]==7&&mpu[0x6b]==0x40);
    assert(eg_i2c_bus_close(&parent)==ESP_ERR_INVALID_STATE);
    assert(eg_peripheral_read(&a,EG_MEASURE_ANGULAR_MDPS,0,&r)==ESP_ERR_NOT_SUPPORTED);
    begin(&a,EG_MEASURE_ACCEL_MG,100,40000);begin(&b,EG_MEASURE_ANGULAR_MDPS,100,120000);
    assert(lis[0x20]==0x57&&mpu[0x6b]==1&&lis_wakes==1&&mpu_wakes==1);
    assert(!eg_i2c_read(&legacy,&v,1,20)&&v==42&&legacy_reads==1);
    assert(eg_peripheral_read(&b,EG_MEASURE_ACCEL_MG,120,&r)==ESP_ERR_INVALID_ARG&&!r.valid);
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,99,&r)==ESP_ERR_INVALID_ARG&&!r.valid&&lis[0x20]==0x57);
    eg_peripheral_reading_t first=finish(&a,EG_MEASURE_ACCEL_MG,40100);
    assert(first.axes[0]==1000&&first.axes[1]==-500&&!first.axes[2]&&lis[0x20]==7);
    r=finish(&b,EG_MEASURE_ANGULAR_MDPS,120100);
    assert(r.axes[0]==1000&&r.axes[1]==-2000&&!r.axes[2]&&mpu[0x6b]==0x40);
    begin(&b,EG_MEASURE_ACCEL_MG,130000,120000);r=finish(&b,EG_MEASURE_ACCEL_MG,250000);
    assert(r.axes[0]==1000&&r.axes[1]==-500&&!r.axes[2]);
    lis_counts[0]=125;lis_counts[2]=50;begin(&a,EG_MEASURE_ACCEL_MG,260000,40000);
    eg_peripheral_reading_t second=finish(&a,EG_MEASURE_ACCEL_MG,300000);
    eg_motion_event_t ev;assert(!eg_motion_delta(&first,&second,200,&ev)&&ev.axes_mask==5&&ev.peak_delta_mg==500&&ev.sampled_us==300000);
    assert(!eg_motion_delta(&first,&second,600,&ev)&&!ev.axes_mask&&ev.peak_delta_mg==500);
    assert(eg_motion_delta(&second,&first,200,&ev)==ESP_ERR_INVALID_ARG&&!ev.axes_mask);
    r=second;r.sampled_us=second.sampled_us+1000001;
    assert(eg_motion_delta(&second,&r,200,&ev)==ESP_ERR_INVALID_ARG&&!ev.peak_delta_mg);
    r=second;r.axes[2]=INT32_MIN;assert(eg_motion_delta(&first,&r,200,&ev)==ESP_ERR_INVALID_RESPONSE&&!ev.axes_mask);
    begin(&a,EG_MEASURE_ACCEL_MG,400000,40000);not_ready=true;
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,440000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid&&lis[0x20]==7);not_ready=false;
    begin(&a,EG_MEASURE_ACCEL_MG,450000,40000);clip=true;
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,490000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid&&lis[0x20]==7);clip=false;
    begin(&b,EG_MEASURE_ACCEL_MG,500000,120000);bad_cfg=true;
    assert(eg_peripheral_read(&b,EG_MEASURE_ACCEL_MG,620000,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid&&mpu[0x6b]==0x40);bad_cfg=false;
    begin(&b,EG_MEASURE_ACCEL_MG,650000,120000);fail_data=true;
    assert(eg_peripheral_read(&b,EG_MEASURE_ACCEL_MG,770000,&r)==ESP_FAIL&&!r.valid&&mpu[0x6b]==0x40);fail_data=false;
    begin(&a,EG_MEASURE_ACCEL_MG,800000,40000);
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,1800001,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid&&lis[0x20]==7);
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,UINT64_MAX-1,&r)==ESP_ERR_INVALID_ARG&&lis[0x20]==7);
    begin(&b,EG_MEASURE_ANGULAR_MDPS,1900000,120000);assert(!eg_peripheral_close(&b)&&mpu[0x6b]==0x40&&clients==2);
    assert(!eg_peripheral_close(&a)&&clients==1&&bus.open&&!eg_peripherals_shutdown(&m));
    /* The common manager also rejects providers returning the wrong shape or range. */
    eg_peripheral_provider_t fake=providers[0];fake.sample=malformed;
    assert(!eg_peripherals_init(&m,&fake,1,&caps,NULL)&&!eg_peripheral_open(&m,&a,"lis3dh",16,&l));
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,0,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid);
    bad_shape=1;assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,0,&r)==ESP_ERR_INVALID_RESPONSE&&!r.valid&&!r.vector);
    assert(!eg_peripheral_close(&a)&&!eg_peripherals_shutdown(&m));
    assert(!eg_peripherals_init(&m,providers,2,&caps,NULL)&&!eg_peripheral_open(&m,&a,"lis3dh",16,&l));
    begin(&a,EG_MEASURE_ACCEL_MG,2000000,40000);fail_stop=true;
    assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,2040000,&r)==ESP_FAIL&&!r.valid&&lis[0x20]==0x57);
    unsigned wakes=lis_wakes;assert(eg_peripheral_read(&a,EG_MEASURE_ACCEL_MG,2100000,&r)==ESP_ERR_INVALID_STATE&&lis_wakes==wakes);
    assert(eg_peripheral_close(&a)==ESP_FAIL&&eg_peripherals_availability(&m,"lis3dh")==EG_PERIPHERAL_QUARANTINED);
    fail_stop=false;assert(!eg_i2c_read(&legacy,&v,1,20)&&v==42);
    assert(!eg_i2c_device_close(&legacy)&&eg_i2c_bus_close(&parent)==ESP_ERR_INVALID_STATE);
    assert(!eg_peripherals_quiescent(&m)&&eg_peripherals_shutdown(&m)==ESP_ERR_INVALID_STATE);
    return 0;
}
