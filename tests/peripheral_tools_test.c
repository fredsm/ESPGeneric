#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "eg_peripheral_tools.h"
#include "eg_peripheral_gpio.h"
#include "eg_peripheral_power.h"
#include "eg_ina219.h"
#include "eg_mcp23017.h"
#include "eg_memory.h"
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
static uint16_t ina[8]={0x399f,1000,(3000<<3)|2};
static uint8_t mcp[22]={255,255};
static unsigned i2c_writes;
static gpio_mode_t modes[7];static bool levels[7];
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
{
    assert(d->open&&n==3&&timeout==20);++i2c_writes;
    if(d->address==65){assert(!w[0]);ina[0]=(uint16_t)(w[1]<<8|w[2]);}
    else {assert(d->address==32&&(w[0]==0||w[0]==20));memcpy(mcp+w[0],w+1,2);}
    return ESP_OK;
}
esp_err_t i2c_master_receive(i2c_master_dev_handle_t d,uint8_t *r,size_t n,int timeout)
{assert(d->open&&timeout==20&&d->address==64&&n==1);r[0]=42;return ESP_OK;}
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t d,const uint8_t *w,size_t wn,uint8_t *r,size_t rn,int timeout)
{
    assert(d->open&&timeout==20&&wn==1&&rn==2);++i2c_reads;if(fail_i2c)return ESP_FAIL;
    if(d->address==65){assert(w[0]<8);uint16_t v=ina[w[0]];r[0]=(uint8_t)(v>>8);r[1]=(uint8_t)v;}
    else {assert(d->address==32&&w[0]<=20);memcpy(r,mcp+w[0],2);}
    return ESP_OK;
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
esp_err_t gpio_config(const gpio_config_t *c)
{
    unsigned p=c->pin_bit_mask==(UINT64_C(1)<<5)?5:6;
    assert(c->pin_bit_mask==(UINT64_C(1)<<p));
    modes[p]=c->mode;return ESP_OK;
}
esp_err_t gpio_set_level(gpio_num_t p,uint32_t v){assert(p==5&&v<=1);levels[p]=v;return ESP_OK;}
esp_err_t gpio_set_direction(gpio_num_t p,gpio_mode_t mode){assert(p==5&&mode==GPIO_MODE_OUTPUT);modes[p]=mode;return ESP_OK;}
int gpio_get_level(gpio_num_t p){assert(p==6&&modes[p]==GPIO_MODE_INPUT);return 1;}
void eg_memory_snapshot(eg_memory_info_t *out){*out=(eg_memory_info_t){.internal.free=123};}
static eg_tools_t tools;
static eg_peripherals_t manager;
static uint64_t now;
static esp_err_t admit(void *ctx,uint8_t owner){(void)ctx;(void)owner;return ESP_OK;}
static esp_err_t retire(void *ctx,uint8_t owner){(void)ctx;for(unsigned k=0;k<55;++k)assert(eg_resources_owner(&resources,(eg_resource_key_t){EG_RESOURCE_GPIO,k})!=owner);return ESP_OK;}
static esp_err_t invoke(uint16_t id,const char *device,uint32_t selector,uint32_t *token)
{
    eg_tool_argument_t args[]={{.type=EG_TOOL_VALUE_TEXT,.value.text=device},{.type=EG_TOOL_VALUE_U32,.value.number=selector}};
    eg_tool_request_t q={.id=id,.arguments=args,.argument_count=id==EG_REF_PERIPHERAL_STATUS?1:2};
    return eg_tools_invoke(&tools,&q,now,token);
}
static eg_tool_status_t result(uint32_t token)
{eg_tool_status_t out;assert(eg_tools_query(&tools,token,&out));return out;}
static void advance(uint64_t delta)
{now+=delta;assert(!eg_tools_pump(&tools,now));}
static void nmea(const char *body)
{
    char line[128];uint8_t sum=0;for(const char *p=body;*p;++p)sum^=(uint8_t)*p;
    int n=snprintf(line,sizeof(line),"$%s*%02X\r\n",body,(unsigned)sum);
    assert(n>0&&(unsigned)n<sizeof(line)&&rxlen==rxpos);memcpy(rxbuf,line,(size_t)n);rxlen=(size_t)n;rxpos=0;
    advance(10000);
}
int main(void)
{
    assert(!eg_board_init());
    eg_resource_policy_t policy={.gpio=eg_board_info()->assignable_gpio_mask,.controllers={[EG_RESOURCE_I2C-1]=1,[EG_RESOURCE_UART-1]=2}};
    eg_resources_init(&resources,&policy);eg_capabilities_t caps;
    assert(eg_capabilities_init(&caps,platform.capabilities,eg_board_declared_capabilities(),EG_CAP_PERIPHERALS|EG_CAP_TOOLS));
    const eg_peripheral_provider_t providers[]={EG_INA219_PROVIDER,EG_MCP23017_PROVIDER,EG_GNSS_PROVIDER,EG_PERIPHERAL_GPIO_PROVIDER};
    assert(eg_peripheral_power_blockers(&manager)==EG_POWER_BLOCK_READY);
    assert(!eg_peripherals_init(&manager,providers,4,&caps,NULL));
    assert(!eg_peripheral_power_blockers(&manager));
    eg_peripheral_diag_t diag;eg_peripheral_device_diag_t detail;
    assert(!eg_peripheral_diagnostics(&manager,&diag)&&diag.ready&&diag.quiescent&&diag.providers==4&&diag.idle==5&&diag.missing>0);
    assert(!eg_peripheral_device_diagnostics(&manager,"ina219",&detail)&&detail.measurements&EG_MEASURE_BIT(EG_MEASURE_CURRENT_MA));
    assert(!eg_peripheral_device_diagnostics(&manager,"missing",&detail)&&detail.availability==EG_PERIPHERAL_NOT_CONFIGURED&&!detail.device);
    assert(!eg_peripheral_tools_bind(&manager,&resources));
    size_t count;const eg_tool_descriptor_t *catalog=eg_peripheral_tools_catalog(&count);assert(count==8);
    assert(eg_tools_init(&tools,catalog,count,&caps));
    const eg_tool_binding_t binding={.admit=admit,.retire=retire,.foreground_owner=16,.background_owner=EG_RESOURCE_NO_OWNER};
    assert(!eg_tools_bind(&tools,&binding));
    const eg_addon_descriptor_t *groups=eg_peripheral_tools_addons(&count);assert(count==3&&groups[2].id==2&&groups[2].count==5);
    assert(!installs&&!i2c_reads&&!resources.count);
    uint32_t token;assert(!invoke(EG_REF_PERIPHERAL_STATUS,"ina219",0,&token));
    assert(result(token).state==EG_TOOL_COMPLETED&&result(token).result.value==EG_PERIPHERAL_IDLE&&!i2c_reads);
    assert(invoke(EG_REF_SENSOR_READING,"ina219",EG_MEASURE_TEMPERATURE_MC,&token)==ESP_ERR_NOT_SUPPORTED&&!resources.count);
    assert(!invoke(EG_REF_ANALOG_MONITOR,"ina219",EG_MEASURE_CURRENT_MA,&token));
    assert(result(token).state==EG_TOOL_RUNNING&&ina[0]==0x399b&&bus.open);
    assert(!eg_peripheral_diagnostics(&manager,&diag)&&diag.active==1&&!diag.quiescent&&eg_peripheral_power_blockers(&manager)==EG_POWER_BLOCK_RESOURCES);
    unsigned before=i2c_reads;advance(24999);assert(i2c_reads==before);advance(1);
    eg_tool_status_t s=result(token);assert(s.state==EG_TOOL_COMPLETED&&s.result.type==EG_TOOL_VALUE_I32&&s.result.value==100);
    assert(!bus.open&&!resources.count&&ina[0]==0x3998&&!eg_peripheral_power_blockers(&manager));
    /* Readiness can be revoked while a conversion is waiting: the tool
     * must immediately retire its own handles, without sampling again. */
    assert(!invoke(EG_REF_ANALOG_MONITOR,"ina219",EG_MEASURE_CURRENT_MA,&token));
    assert(eg_capabilities_set_ready(&caps,EG_CAP_PERIPHERALS,false));
    assert(eg_peripheral_power_blockers(&manager)==EG_POWER_BLOCK_READY);
    assert(eg_tools_next_due(&tools)==0);
    assert(eg_tools_pump(&tools,now)==ESP_ERR_INVALID_STATE);
    assert(result(token).state==EG_TOOL_FAILED&&!resources.count&&!bus.open&&ina[0]==0x3998);
    assert(eg_capabilities_set_ready(&caps,EG_CAP_PERIPHERALS,true));
    assert(!eg_peripheral_power_blockers(&manager));
    assert(!invoke(EG_REF_SENSOR_READING,"ina219",EG_MEASURE_POWER_MW,&token));assert(!eg_tools_cancel_run(&tools,token));
    assert(!bus.open&&!resources.count&&ina[0]==0x3998);
    eg_i2c_bus_t other={0};assert(!eg_i2c_bus_open(&other,&resources,7,"sensor-bus"));
    assert(invoke(EG_REF_ANALOG_MONITOR,"ina219",EG_MEASURE_CURRENT_MA,&token)==ESP_ERR_INVALID_STATE);
    assert(bus.open&&resources.count==3);assert(!eg_i2c_bus_close(&other));
    /* An I2C identity/read failure before conversion must not leak its
     * opened parent bus, or interfere with a later tool. */
    fail_i2c=true;
    assert(invoke(EG_REF_ANALOG_MONITOR,"ina219",EG_MEASURE_CURRENT_MA,&token)==ESP_FAIL);
    fail_i2c=false;
    assert(result(token).state==EG_TOOL_FAILED&&!resources.count&&!bus.open&&!clients);
    assert(!eg_peripheral_power_blockers(&manager));
    assert(!invoke(EG_REF_PERIPHERAL_STATUS,"gpio-in",0,&token)&&result(token).result.value==EG_PERIPHERAL_IDLE);
    assert(!invoke(EG_REF_SENSOR_READING,"gpio-in",EG_MEASURE_LEVEL,&token)&&result(token).result.value==1);
    assert(invoke(EG_REF_SENSOR_READING,"gpio-out",EG_MEASURE_LEVEL,&token)==ESP_ERR_NOT_SUPPORTED&&modes[5]==GPIO_MODE_DISABLE);
    assert(!invoke(EG_REF_GPIO_CONTROL,"gpio-in",0,&token)&&result(token).result.value==1&&modes[6]==GPIO_MODE_DISABLE);
    assert(invoke(EG_REF_GPIO_CONTROL,"gpio-in",2,&token)==ESP_ERR_INVALID_ARG);
    assert(!invoke(EG_REF_GPIO_CONTROL,"gpio-out",2,&token)&&levels[5]&&modes[5]==GPIO_MODE_OUTPUT&&resources.count==1);
    assert(!eg_tools_cancel_run(&tools,token)&&modes[5]==GPIO_MODE_DISABLE&&!resources.count);
    assert(!invoke(EG_REF_GPIO_CONTROL,"mcp23017",9*4+2,&token)&&mcp[1]==253&&mcp[21]==2);
    advance(100000);assert(result(token).state==EG_TOOL_COMPLETED&&mcp[1]==255&&!bus.open&&!resources.count);
    assert(invoke(EG_REF_GPIO_CONTROL,"mcp23017",2*4+2,&token)==ESP_ERR_NOT_SUPPORTED);
    assert(!invoke(EG_REF_GNSS_STATUS,"gnss",1,&token)&&installed);
    nmea("GNRMC,123519.250,A,4807.038,N,01131.000,E,22.4,84.4,290224,,,A");
    assert(result(token).state==EG_TOOL_COMPLETED&&result(token).result.value==481173000&&!installed&&!resources.count);
    assert(!invoke(EG_REF_GNSS_STATUS,"gnss",0,&token));advance(5000000);
    assert(result(token).state==EG_TOOL_COMPLETED&&!result(token).result.value&&!installed);
    assert(!invoke(EG_REF_GNSS_STATUS,"gnss",1,&token));now+=5000000;
    assert(eg_tools_pump(&tools,now)==ESP_ERR_NOT_FOUND);
    assert(result(token).state==EG_TOOL_FAILED&&!installed&&!resources.count);
    assert(!invoke(EG_REF_GNSS_STATUS,"gnss",0,&token));
    fail_uart=true;now+=10000;
    assert(eg_tools_pump(&tools,now)==ESP_FAIL);
    fail_uart=false;
    assert(result(token).state==EG_TOOL_FAILED&&!installed&&!resources.count);
    assert(!invoke(EG_REF_GNSS_STATUS,"gnss",0,&token));fail_delete=true;
    assert(eg_tools_cancel_run(&tools,token)==ESP_FAIL&&result(token).state==EG_TOOL_CLEANUP_FAILED);
    assert(eg_peripheral_power_blockers(&manager)==EG_POWER_BLOCK_RESOURCES&&resources.count==2);
    assert(!eg_peripheral_diagnostics(&manager,&diag)&&diag.quarantined==1&&!diag.active&&diag.quarantined_mask);
    assert(!eg_tools_shutdown(&tools)&&eg_peripherals_shutdown(&manager)==ESP_ERR_INVALID_STATE);
    return 0;
}
