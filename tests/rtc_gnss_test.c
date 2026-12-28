#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "eg_ds3231.h"
#include "eg_gnss.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define TARGET "esp32s3"
#else
#define TARGET "esp32p4"
#endif
static const eg_platform_info_t platform={.target=TARGET,.silicon_gpio_mask=(UINT64_C(1)<<55)-1,
    .capabilities=EG_CAP_GPIO|EG_CAP_I2C|EG_CAP_UART|EG_CAP_WIFI};
const eg_platform_info_t *eg_platform_info(void){return &platform;}
bool eg_platform_gpio_exists(unsigned pin){return pin<55;}
struct i2c_stub_bus {bool open;};
struct i2c_stub_device {bool open;unsigned address;};
static struct i2c_stub_bus bus;
static struct i2c_stub_device devices[128];
static unsigned clients,i2c_reads;
static uint8_t rtc[16]={0x59,0x58,0x23,4,0x29,0x02,0x24};
static bool fail_i2c,fail_delete,fail_uart;
esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *cfg,i2c_master_bus_handle_t *out)
{assert(!bus.open&&cfg->i2c_port==0);bus.open=true;*out=&bus;return ESP_OK;}
esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t b)
{assert(b==&bus&&bus.open&&!clients);bus.open=false;return ESP_OK;}
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b,const i2c_device_config_t *cfg,i2c_master_dev_handle_t *out)
{assert(b==&bus&&bus.open&&cfg->scl_speed_hz==100000);unsigned a=cfg->device_address;assert(a<128&&!devices[a].open);devices[a]=(struct i2c_stub_device){true,a};*out=&devices[a];++clients;return ESP_OK;}
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t d)
{assert(d->open);d->open=false;--clients;return ESP_OK;}
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t d,const uint8_t *w,size_t n,int timeout)
{(void)d;(void)w;(void)n;(void)timeout;assert(!"RTC must not write");return ESP_FAIL;}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *r,size_t n,int timeout)
{assert(d->open&&timeout==20&&d->address==64&&n==1);r[0]=42;return ESP_OK;}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t wn,uint8_t *r,size_t rn,int timeout)
{
    assert(d->open&&d->address==104&&timeout==20&&wn==1&&w[0]+rn<=sizeof(rtc));
    assert((w[0]==15&&rn==1)||(w[0]==0&&rn==7)||(w[0]==14&&rn==2));++i2c_reads;
    if(fail_i2c)return ESP_FAIL;
    memcpy(r,rtc+w[0],rn);return ESP_OK;
}
static bool installed;
static unsigned installs,deletes,reads;
static uint8_t rxbuf[512];
static size_t rxlen,rxpos;
static eg_resources_t resources;
static void owned(int p)
{
    assert(p==1);
    uint8_t owner=eg_resources_owner(&resources,(eg_resource_key_t){EG_RESOURCE_UART,1});
    assert(owner!=EG_RESOURCE_NO_OWNER&&eg_resources_owner(&resources,(eg_resource_key_t){EG_RESOURCE_GPIO,4})==owner);
}
bool uart_is_driver_installed(int p){assert(p==1);return installed;}
esp_err_t uart_driver_install(int p,int rx,int tx,int queues,void *queue,int flags)
{owned(p);assert(!installed&&rx==256&&!tx&&!queues&&!queue&&!flags);installed=true;++installs;rxlen=rxpos=0;return ESP_OK;}
esp_err_t uart_param_config(int p,const uart_config_t *c)
{owned(p);assert(installed&&c->baud_rate==9600&&c->data_bits==UART_DATA_8_BITS&&c->stop_bits==UART_STOP_BITS_1);return ESP_OK;}
esp_err_t uart_set_mode(int p,uart_mode_t m){owned(p);assert(m==UART_MODE_UART);return ESP_OK;}
esp_err_t uart_get_baudrate(int p,uint32_t *rate){owned(p);*rate=9600;return ESP_OK;}
esp_err_t uart_set_pin(int p,int tx,int rx,int rts,int cts)
{owned(p);assert(tx==-1&&rx==4&&rts==-1&&cts==-1);return ESP_OK;}
esp_err_t uart_driver_delete(int p)
{owned(p);assert(installed);if(fail_delete)return ESP_FAIL;installed=false;++deletes;return ESP_OK;}
int uart_read_bytes(int p,void *buf,uint32_t n,TickType_t wait)
{
    owned(p);assert(installed&&!wait);++reads;if(fail_uart)return -1;
    size_t left=rxlen-rxpos;if(n>left)n=(uint32_t)left;
    memcpy(buf,rxbuf+rxpos,n);rxpos+=n;return (int)n;
}
int uart_tx_chars(int p,const char *b,uint32_t n)
{(void)p;(void)b;(void)n;assert(!"GNSS must not transmit");return -1;}
esp_err_t uart_wait_tx_done(int p,TickType_t t)
{(void)p;(void)t;assert(!"RX-only UART must not wait for TX");return ESP_FAIL;}
esp_err_t gpio_reset_pin(gpio_num_t p){assert(p==4&&!installed);return ESP_OK;}
esp_err_t gpio_set_pull_mode(gpio_num_t p,gpio_pull_mode_t mode){assert(p==4&&mode==GPIO_FLOATING&&!installed);return ESP_OK;}
static uint64_t now;
static void data(eg_gnss_t *g,const char *p,size_t n)
{
    assert(rxlen==rxpos&&n<=sizeof(rxbuf));memcpy(rxbuf,p,n);rxlen=n;rxpos=0;
    now+=10000;assert(!eg_gnss_poll(g,now));
}
static void frame(eg_gnss_t *g,const char *body,bool valid)
{
    char line[128];uint8_t sum=0;for(const char *p=body;*p;++p)sum^=(uint8_t)*p;
    if(!valid)sum^=1;
    int n=snprintf(line,sizeof(line),"$%s*%02X\r\n",body,(unsigned)sum);assert(n>0&&(unsigned)n<sizeof(line));
    /* Arbitrary split, including checksum and CR/LF across polling calls. */
    for(int i=0;i<n;){size_t count=(size_t)(n-i);if(count>17)count=17;data(g,line+i,count);i+=(int)count;}
}
static eg_gnss_fix_t fix(eg_gnss_t *g)
{eg_gnss_fix_t f;assert(!eg_gnss_snapshot(g,now,&f)&&f.valid);return f;}
static void nofix(eg_gnss_t *g)
{eg_gnss_fix_t f;assert(eg_gnss_snapshot(g,now,&f)==ESP_ERR_NOT_FOUND&&!f.valid&&!f.available);}
static const char *rmc="GNRMC,123519.250,A,4807.038,N,01131.000,E,22.4,84.4,290224,,,A";
static const char *gga="GNGGA,123519.250,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,";
int main(void)
{
    assert(!eg_board_init());
    eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask,.controllers={[EG_RESOURCE_I2C-1]=1,[EG_RESOURCE_UART-1]=2}};
    eg_resources_init(&resources,&policy);eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS));
    const eg_peripheral_provider_t providers[]={EG_DS3231_PROVIDER,EG_GNSS_PROVIDER};
    eg_peripherals_t m={0};assert(!eg_peripherals_init(&m,providers,2,&caps,NULL)&&!installs&&!i2c_reads);
    eg_i2c_bus_t parent={0};assert(!eg_i2c_bus_open(&parent,&resources,7,"sensor-bus"));
    eg_i2c_device_t raw={0};assert(!eg_i2c_device_open(&raw,&parent,8,"legacy","i2c"));
    eg_ds3231_t r={.io.bus=&parent};eg_gnss_t g={.resources=&resources};
    eg_peripheral_session_t a={0},b={0},duplicate={0};eg_utc_t utc;
    rtc[15]=0x10;assert(eg_peripheral_open(&m,&a,"rtc",16,&r)==ESP_ERR_INVALID_RESPONSE&&clients==1);
    rtc[15]=0x80;assert(!eg_peripheral_open(&m,&a,"rtc",16,&r));
    assert(eg_ds3231_read(&r,&utc)==ESP_ERR_INVALID_RESPONSE&&!utc.year);rtc[15]=0;
    assert(!eg_ds3231_read(&r,&utc)&&utc.year==2024&&utc.month==2&&utc.day==29&&utc.hour==23);
    rtc[2]=0x52;assert(!eg_ds3231_read(&r,&utc)&&utc.hour==0);
    rtc[2]=0x72;assert(!eg_ds3231_read(&r,&utc)&&utc.hour==12);
    rtc[6]=0x23;assert(eg_ds3231_read(&r,&utc)==ESP_ERR_INVALID_RESPONSE&&!utc.year);rtc[6]=0x24;
    rtc[5]=0x82;assert(eg_ds3231_read(&r,&utc)==ESP_ERR_INVALID_RESPONSE);rtc[5]=2;
    rtc[1]=0x6a;assert(eg_ds3231_read(&r,&utc)==ESP_ERR_INVALID_RESPONSE);rtc[1]=0x58;
    rtc[14]=0x80;assert(eg_ds3231_read(&r,&utc)==ESP_ERR_INVALID_RESPONSE);rtc[14]=0;
    fail_i2c=true;assert(eg_ds3231_read(&r,&utc)==ESP_FAIL&&!utc.year);fail_i2c=false;
    assert(!eg_peripheral_open(&m,&b,"gnss",17,&g)&&installed&&installs==1);
    eg_gnss_t other={.resources=&resources};assert(eg_peripheral_open(&m,&duplicate,"gnss",18,&other)==ESP_ERR_INVALID_STATE);
    nofix(&g);data(&g,"",0); /* first empty poll establishes fresh ring */
    frame(&g,gga,true);nofix(&g);frame(&g,rmc,true);
    eg_gnss_fix_t f=fix(&g);
    assert(f.latitude_e7==481173000&&f.longitude_e7==115166667&&f.speed_mmps==11524&&f.heading_mdeg==84400);
    assert(f.utc.year==2024&&f.utc.millisecond==250&&f.satellites==8&&f.quality==1&&f.altitude_mm==545400&&f.available==15);
    uint64_t stamp=f.sampled_us;frame(&g,rmc,true);assert(fix(&g).sampled_us==stamp);
    frame(&g,"GNRMC,123519.250,A,4807.138,N,01131.000,E,22.4,84.4,290224,,,A",true);nofix(&g);
    frame(&g,rmc,true);assert(fix(&g).valid);
    frame(&g,"GNRMC,123520,A,0000.000,N,00000.000,E,,,290224,,,A",true);
    f=fix(&g);assert(!f.latitude_e7&&!f.longitude_e7&&!f.available&&f.utc.second==20);
    frame(&g,"GNGGA,123521,0000.000,N,00000.000,E,1,10,0.8,1.0,M,0,M,,",true);
    assert(!fix(&g).available); /* different epoch */
    frame(&g,"GNRMC,123521,A,0000.000,N,00000.000,E,0,0,290224,,,A",false);
    assert(fix(&g).utc.second==20); /* checksum rejected */
    frame(&g,"GNRMC,123521,A,9000.01,N,00000.000,E,0,0,290224,,,A",true);nofix(&g);
    frame(&g,rmc,true);frame(&g,"GNGGA,123519.250,,,,,0,00,99.99,,,,,,",true);nofix(&g);
    frame(&g,"GNRMC,123521,A,4807.038,N,01131.000,E,0,0,290224,,,E",true);nofix(&g);
    frame(&g,"GNRMC,123521,A,4807.038,N,01131.000,E,0,0,290223,,,A",true);nofix(&g);
    frame(&g,"GNRMC,123521,A,4807.038,S,01131.000,W,0,0,290224,,,A",true);
    f=fix(&g);assert(f.latitude_e7==-481173000&&f.longitude_e7==-115166667&&f.speed_mmps==0&&(f.available&EG_GNSS_SPEED));
    char junk[128];memset(junk,'X',sizeof(junk));data(&g,junk,sizeof(junk));nofix(&g);
    data(&g,"",0);frame(&g,rmc,true);assert(fix(&g).valid);
    now+=EG_GNSS_POLL_MAX_GAP_US+1;nofix(&g);assert(!eg_gnss_poll(&g,now));nofix(&g);
    frame(&g,rmc,true);assert(fix(&g).valid);
    assert(eg_gnss_poll(&g,now-1)==ESP_ERR_INVALID_ARG);nofix(&g);
    data(&g,"",0);frame(&g,rmc,true);
    for(unsigned i=0;i<21;++i){now+=100000;assert(!eg_gnss_poll(&g,now));}
    nofix(&g);
    fail_uart=true;assert(eg_gnss_poll(&g,now)==ESP_FAIL);nofix(&g);fail_uart=false;
    uint8_t v;assert(!eg_i2c_read(&raw,&v,1,20)&&v==42);
    assert(!eg_peripheral_close(&b)&&!installed&&deletes==1);
    assert(!eg_peripheral_close(&a)&&!eg_i2c_device_close(&raw)&&!eg_i2c_bus_close(&parent)&&!resources.count);
    assert(!eg_peripherals_shutdown(&m));
    assert(!eg_peripherals_init(&m,providers,2,&caps,NULL)&&!eg_peripheral_open(&m,&b,"gnss",17,&g));
    fail_delete=true;assert(eg_peripheral_close(&b)==ESP_FAIL&&eg_peripherals_availability(&m,"gnss")==EG_PERIPHERAL_QUARANTINED);
    assert(eg_peripherals_shutdown(&m)==ESP_ERR_INVALID_STATE&&resources.count==2);
    return 0;
}
