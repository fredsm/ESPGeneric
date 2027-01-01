#include "eg_peripheral_tools.h"
#include "eg_features_generated.h"
#include <string.h>
#if defined(EG_BUILD_HAS_ADC_NATIVE)
#include "eg_adc_native.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_PULSE_NATIVE)
#include "eg_pulse_native.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_SHT31)
#include "eg_sht31.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_BME280)
#include "eg_bme280.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_BH1750)
#include "eg_bh1750.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_LIS3DH)
#include "eg_lis3dh.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_MPU6050)
#include "eg_mpu6050.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_INA219)
#include "eg_ina219.h"
#define PT_SENSOR 1
#endif
#if defined(EG_BUILD_HAS_SENSOR_DS18B20)
#include "eg_ds18b20.h"
#define PT_SENSOR 1
#endif
#ifdef EG_BUILD_HAS_GPIO
#include "eg_peripheral_gpio.h"
#define PT_SENSOR 1
#endif
#ifdef EG_BUILD_HAS_GPIO_MCP23017
#include "eg_mcp23017.h"
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
#include "eg_gnss.h"
#ifdef EG_GPS
#include "eg_gps.h"
#endif
#endif
#ifdef EG_BUILD_HAS_I2C
#include "eg_i2c.h"
#endif
#if defined(EG_BUILD_HAS_GPIO)||defined(EG_BUILD_HAS_GPIO_MCP23017)
#define PT_GPIO 1
#endif
#if defined(EG_BUILD_HAS_ADC_NATIVE)||defined(EG_BUILD_HAS_SENSOR_INA219)
#define PT_ANALOG 1
#endif
#if defined(PT_SENSOR)||defined(PT_GPIO)||defined(EG_BUILD_HAS_GNSS_NMEA)
#define PT_OPERATION 1
#endif
enum { PT_NONE,PT_MEASURE,PT_NATIVE_GPIO,PT_EXPANDER,PT_GNSS };
typedef struct {
    eg_peripherals_t *manager;
    eg_resources_t *resources;
#ifdef PT_OPERATION
    eg_peripheral_session_t session;
#ifdef EG_BUILD_HAS_I2C
    eg_i2c_bus_t bus;
    bool bus_attempted;
#endif
    union {
#if defined(EG_BUILD_HAS_ADC_NATIVE)
        eg_adc_native_t adc;
#endif
#if defined(EG_BUILD_HAS_PULSE_NATIVE)
        eg_pulse_native_t pulse;
#endif
#if defined(EG_BUILD_HAS_SENSOR_SHT31)
        eg_sht31_t sht;
#endif
#if defined(EG_BUILD_HAS_SENSOR_BME280)
        eg_bme280_t bme;
#endif
#if defined(EG_BUILD_HAS_SENSOR_BH1750)
        eg_bh1750_t bh;
#endif
#if defined(EG_BUILD_HAS_SENSOR_LIS3DH)
        eg_lis3dh_t lis;
#endif
#if defined(EG_BUILD_HAS_SENSOR_MPU6050)
        eg_mpu6050_t mpu;
#endif
#if defined(EG_BUILD_HAS_SENSOR_INA219)
        eg_ina219_t ina;
#endif
#if defined(EG_BUILD_HAS_SENSOR_DS18B20)
        eg_ds18b20_t ds;
#endif
#ifdef EG_BUILD_HAS_GPIO
        eg_peripheral_gpio_t gpio;
#endif
#ifdef EG_BUILD_HAS_GPIO_MCP23017
        eg_mcp23017_t mcp;
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
        eg_gnss_t gnss;
#endif
    } driver;
    uint64_t deadline;
    uint8_t mode,kind,axis;
    bool level;
#endif
} reference_t;
static reference_t ref;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(reference_t)<=384,"optional reference tool scratch budget");
#endif
esp_err_t eg_peripheral_tools_bind(eg_peripherals_t *m,eg_resources_t *resources)
{
    if(!m||!m->initialized||!resources)return ESP_ERR_INVALID_ARG;
#ifdef PT_OPERATION
    if(ref.mode||ref.session.self)return ESP_ERR_INVALID_STATE;
#endif
    if(ref.manager&&(ref.manager!=m||ref.resources!=resources))return ESP_ERR_INVALID_STATE;
    ref.manager=m;ref.resources=resources;return ESP_OK;
}
static esp_err_t status(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;(void)now;(void)n;
    eg_peripheral_device_diag_t diag;
    esp_err_t e=eg_peripheral_device_diagnostics(ref.manager,a[0].value.text,&diag);
    if(!e){next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_U32,.value=diag.availability};next->complete=true;}
    return e;
}
static esp_err_t finished(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{(void)ctx;(void)owner;(void)now;(void)next;return ESP_ERR_INVALID_STATE;}
#ifdef PT_OPERATION
static esp_err_t release(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{
    (void)ctx;(void)owner;(void)reason;
#ifdef PT_OPERATION
    esp_err_t e=ESP_OK;
#if defined(EG_GPS) && defined(EG_BUILD_HAS_GNSS_NMEA)
    if(ref.mode==PT_GNSS && !ref.session.self)e=eg_gps_request(GPS_STATUS,false,0);
#endif
    if(!e&&ref.session.self)e=eg_peripheral_close(&ref.session);
    if(e)return e; /* preserve the private context and parent after quarantine */
#ifdef EG_BUILD_HAS_I2C
    if(ref.bus_attempted){
        e=eg_i2c_bus_close(&ref.bus);if(e)return e;
        ref.bus=(eg_i2c_bus_t){0};ref.bus_attempted=false;
    }
#endif
    memset(&ref.driver,0,sizeof(ref.driver));ref.mode=0;ref.deadline=0;
#endif
    return ESP_OK;
}
#endif
/* Status is synchronous and may never retire an operation owned by another
 * tool. Tool runtime denies overlapping foreground invocations. */
static esp_err_t status_stop(void *ctx,uint8_t owner,eg_tool_exit_t reason)
{(void)ctx;(void)owner;(void)reason;return ESP_OK;}
static const eg_tool_ops_t status_ops={.start=status,.step=finished,.stop=status_stop,.argument_types={EG_TOOL_VALUE_TEXT}};
#if defined(PT_SENSOR)||defined(EG_BUILD_HAS_GPIO_MCP23017)
#ifdef EG_BUILD_HAS_I2C
static esp_err_t open_bus(const eg_board_device_t *d,uint8_t owner)
{
    size_t count;const eg_board_interface_t *ports=eg_board_interfaces(&count);
    if(!ports||d->interface_index>=count||ports[d->interface_index].kind!=EG_BOARD_I2C)return ESP_ERR_INVALID_ARG;
    ref.bus_attempted=true;
    return eg_i2c_bus_open(&ref.bus,ref.resources,owner,ports[d->interface_index].id);
}
#endif
static esp_err_t ready_device(const char *id,eg_peripheral_device_diag_t *diag)
{
    esp_err_t e=eg_peripheral_device_diagnostics(ref.manager,id,diag);if(e)return e;
    if(diag->availability==EG_PERIPHERAL_NOT_CONFIGURED)return ESP_ERR_NOT_FOUND;
    if(diag->availability==EG_PERIPHERAL_MISSING_PROVIDER||diag->availability==EG_PERIPHERAL_UNSUPPORTED)return ESP_ERR_NOT_SUPPORTED;
    return diag->availability==EG_PERIPHERAL_IDLE?ESP_OK:ESP_ERR_INVALID_STATE;
}
#endif
#ifdef EG_BUILD_HAS_GPIO
esp_err_t eg_peripheral_gpio_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_peripheral_gpio_t *g=context;
    if(!g||!g->resources||!d||!d->peripheral||eg_board_find_device(d->id)!=d)return ESP_ERR_INVALID_ARG;
    return eg_gpio_open(&g->gpio,g->resources,owner,d->id);
}
esp_err_t eg_peripheral_gpio_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    (void)now;eg_peripheral_gpio_t *g=context;
    if(!g||!out||kind!=EG_MEASURE_LEVEL)return ESP_ERR_INVALID_ARG;
    bool level=false;esp_err_t e=eg_gpio_read(&g->gpio,&level);
    if(!e){out->valid=true;out->value=level;}
    return e;
}
esp_err_t eg_peripheral_gpio_close(void *context)
{eg_peripheral_gpio_t *g=context;return g?eg_gpio_close(&g->gpio):ESP_OK;}
#endif
#ifdef PT_SENSOR
static void *sensor_context(const char *driver)
{
#ifdef EG_BUILD_HAS_GPIO
    if(!strcmp(driver,"gpio")){ref.driver.gpio.resources=ref.resources;return &ref.driver.gpio;}
#endif
#ifdef EG_BUILD_HAS_ADC_NATIVE
    if(!strcmp(driver,"adc-native")){ref.driver.adc.resources=ref.resources;return &ref.driver.adc;}
#endif
#ifdef EG_BUILD_HAS_PULSE_NATIVE
    if(!strcmp(driver,"pulse-native")){ref.driver.pulse.resources=ref.resources;return &ref.driver.pulse;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_DS18B20
    if(!strcmp(driver,"sensor-ds18b20")){ref.driver.ds.resources=ref.resources;return &ref.driver.ds;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_SHT31
    if(!strcmp(driver,"sensor-sht31")){ref.driver.sht.io.bus=&ref.bus;return &ref.driver.sht;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_BME280
    if(!strcmp(driver,"sensor-bme280")){ref.driver.bme.io.bus=&ref.bus;return &ref.driver.bme;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_BH1750
    if(!strcmp(driver,"sensor-bh1750")){ref.driver.bh.io.bus=&ref.bus;return &ref.driver.bh;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_LIS3DH
    if(!strcmp(driver,"sensor-lis3dh")){ref.driver.lis.motion.io.bus=&ref.bus;return &ref.driver.lis;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_MPU6050
    if(!strcmp(driver,"sensor-mpu6050")){ref.driver.mpu.motion.io.bus=&ref.bus;return &ref.driver.mpu;}
#endif
#ifdef EG_BUILD_HAS_SENSOR_INA219
    if(!strcmp(driver,"sensor-ina219")){ref.driver.ina.io.bus=&ref.bus;return &ref.driver.ina;}
#endif
    return NULL;
}
static esp_err_t measurement(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;
    if(now>ref.deadline)return ESP_ERR_INVALID_RESPONSE;
    eg_peripheral_reading_t reading;
    esp_err_t e=eg_peripheral_read(&ref.session,(eg_measure_kind_t)ref.kind,now,&reading);
    if(e)return e;
    if(!reading.valid){if(reading.next_due_us>ref.deadline)return ESP_ERR_INVALID_RESPONSE;next->due_us=reading.next_due_us;return ESP_OK;}
    next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_I32,.value=(uint32_t)(reading.vector?reading.axes[ref.axis]:reading.value)};
    next->complete=true;return ESP_OK;
}
static esp_err_t sensor_start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)n;
    if(ref.mode)return ESP_ERR_INVALID_STATE;
    uint32_t selector=a[1].value.number;unsigned kind=selector&255u,axis=selector>>8;
    if(now>=UINT64_MAX-1000000||kind<=EG_MEASURE_NONE||kind>=EG_MEASURE_COUNT||axis>2||(!eg_measure_is_vector((eg_measure_kind_t)kind)&&axis))return ESP_ERR_INVALID_ARG;
    eg_peripheral_device_diag_t diag;esp_err_t e=ready_device(a[0].value.text,&diag);if(e)return e;
    if(!(diag.measurements&EG_MEASURE_BIT(kind)))return ESP_ERR_NOT_SUPPORTED;
    void *driver=sensor_context(diag.device->driver);if(!driver)return ESP_ERR_NOT_SUPPORTED;
    ref.mode=PT_MEASURE;ref.kind=(uint8_t)kind;ref.axis=(uint8_t)axis;ref.deadline=now+1000000;
#ifdef EG_BUILD_HAS_I2C
    if(diag.device->kind==EG_BOARD_I2C){e=open_bus(diag.device,owner);if(e)return e;}
#endif
    e=eg_peripheral_open(ref.manager,&ref.session,diag.device->id,owner,driver);
    return e?e:measurement(ctx,owner,now,next);
}
static const eg_tool_ops_t sensor_ops={.start=sensor_start,.step=measurement,.stop=release,.argument_types={EG_TOOL_VALUE_TEXT,EG_TOOL_VALUE_U32}};
#ifdef PT_ANALOG
static esp_err_t analog(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    uint32_t k=a[1].value.number;
    if(k!=EG_MEASURE_VOLTAGE_MV&&k!=EG_MEASURE_CURRENT_MA&&k!=EG_MEASURE_POWER_MW)return ESP_ERR_INVALID_ARG;
    return sensor_start(ctx,owner,now,a,n,next);
}
static const eg_tool_ops_t analog_ops={.start=analog,.step=measurement,.stop=release,.argument_types={EG_TOOL_VALUE_TEXT,EG_TOOL_VALUE_U32}};
#endif
#endif
#ifdef PT_GPIO
static esp_err_t gpio_done(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;
    if(now<ref.deadline){next->due_us=ref.deadline;return ESP_OK;}
    next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_BOOL,.value=ref.level};next->complete=true;return ESP_OK;
}
static esp_err_t gpio_start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)ctx;(void)n;
    if(ref.mode)return ESP_ERR_INVALID_STATE;
    uint32_t select=a[1].value.number,op=select&3u,pin=select>>2;
    if(op>2||pin>15||now>=UINT64_MAX-100000)return ESP_ERR_INVALID_ARG;
    const eg_board_device_t *d=eg_board_find_device(a[0].value.text);
    if(!d)return ESP_ERR_NOT_FOUND;
    esp_err_t e=ESP_ERR_NOT_SUPPORTED;bool level=false;
#ifdef EG_BUILD_HAS_GPIO
    if(d->kind==EG_BOARD_GPIO&&!strcmp(d->driver,"gpio")){
        if(pin||!d->peripheral||d->config.gpio.output!=(op!=0))return ESP_ERR_INVALID_ARG;
        eg_peripheral_device_diag_t diag;e=ready_device(d->id,&diag);if(e)return e;
        ref.mode=PT_NATIVE_GPIO;ref.driver.gpio.resources=ref.resources;
        e=eg_peripheral_open(ref.manager,&ref.session,d->id,owner,&ref.driver.gpio);
        if(!e)e=op?eg_gpio_write(&ref.driver.gpio.gpio,op==2):eg_gpio_read(&ref.driver.gpio.gpio,&level);
    }
#endif
#ifdef EG_BUILD_HAS_GPIO_MCP23017
    if(d->kind==EG_BOARD_I2C&&!strcmp(d->driver,"gpio-mcp23017")){
        eg_peripheral_device_diag_t diag;e=ready_device(d->id,&diag);if(e)return e;
        uint16_t mask=op?d->config.i2c.expander.outputs:d->config.i2c.expander.inputs;
        if(!(mask&(1u<<pin)))return ESP_ERR_NOT_SUPPORTED;
        ref.mode=PT_EXPANDER;ref.driver.mcp.io.bus=&ref.bus;
        e=open_bus(d,owner);
        if(!e)e=eg_peripheral_open(ref.manager,&ref.session,d->id,owner,&ref.driver.mcp);
        if(!e)e=eg_mcp23017_claim(&ref.driver.mcp,owner,(uint8_t)pin,op!=0);
        if(!e)e=op?eg_mcp23017_write(&ref.driver.mcp,owner,(uint8_t)pin,op==2):eg_mcp23017_read(&ref.driver.mcp,owner,(uint8_t)pin,&level);
    }
#endif
    if(e)return e;
    if(op){ref.level=op==2;ref.deadline=now+100000;next->due_us=ref.deadline;return ESP_OK;}
    next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_BOOL,.value=level};next->complete=true;return ESP_OK;
}
static const eg_tool_ops_t gpio_ops={.start=gpio_start,.step=gpio_done,.stop=release,.argument_types={EG_TOOL_VALUE_TEXT,EG_TOOL_VALUE_U32}};
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
static esp_err_t gnss_step(void *ctx,uint8_t owner,uint64_t now,eg_tool_next_t *next)
{
    (void)ctx;(void)owner;
    /* Deadline checked before consuming another UART chunk. */
    if(now>=ref.deadline){
        if(ref.kind)return ESP_ERR_NOT_FOUND;
        next->complete=true;next->result=(eg_tool_result_t){.type=EG_TOOL_VALUE_BOOL};return ESP_OK;
    }
    eg_gnss_fix_t f;
    esp_err_t e;
#ifdef EG_GPS
    if(!ref.session.self){
        if(!(eg_gps.clients&GPS_STATUS))return ESP_ERR_INVALID_STATE;
        eg_gps_poll(now);f=eg_gps.live;e=eg_gps.fresh?ESP_OK:ESP_ERR_NOT_FOUND;
    }else
#endif
    {
        e=eg_gnss_poll(&ref.driver.gnss,now);if(e)return e;
        e=eg_gnss_snapshot(&ref.driver.gnss,now,&f);
    }
    if(e==ESP_ERR_NOT_FOUND){next->due_us=ref.deadline-now<10000?ref.deadline:now+10000;return ESP_OK;}
    if(e)return e;
    int32_t v=0;uint8_t avail=0;
    switch(ref.kind){
        case 0:v=1;break;
        case 1:v=f.latitude_e7;break;
        case 2:v=f.longitude_e7;break;
        case 3:v=f.altitude_mm;avail=EG_GNSS_ALTITUDE;break;
        case 4:v=f.speed_mmps;avail=EG_GNSS_SPEED;break;
        case 5:v=f.heading_mdeg;avail=EG_GNSS_HEADING;break;
        case 6:v=f.satellites;avail=EG_GNSS_SATELLITES;break;
        case 7:v=f.quality;avail=EG_GNSS_SATELLITES;break;
        default:return ESP_ERR_INVALID_ARG;
    }
    if(avail&&!(f.available&avail)){next->due_us=ref.deadline-now<10000?ref.deadline:now+10000;return ESP_OK;}
    next->result=(eg_tool_result_t){.type=ref.kind?EG_TOOL_VALUE_I32:EG_TOOL_VALUE_BOOL,.value=(uint32_t)v};
    next->complete=true;return ESP_OK;
}
static esp_err_t gnss_start(void *ctx,uint8_t owner,uint64_t now,const eg_tool_argument_t *a,size_t n,eg_tool_next_t *next)
{
    (void)n;
    if(ref.mode)return ESP_ERR_INVALID_STATE;
    uint32_t field=a[1].value.number;
    if(field>7||now>=UINT64_MAX-5010000)return ESP_ERR_INVALID_ARG;
    const eg_board_device_t *d=eg_peripherals_find(ref.manager,a[0].value.text);
    if(!d)return ESP_ERR_NOT_FOUND;
    if(d->kind!=EG_BOARD_UART||strcmp(d->driver,"gnss-nmea"))return ESP_ERR_NOT_SUPPORTED;
    ref.mode=PT_GNSS;ref.kind=(uint8_t)field;ref.deadline=now+5000000;ref.driver.gnss.resources=ref.resources;
    esp_err_t e;
#ifdef EG_GPS
    if(eg_gps.device && !strcmp(d->id,eg_gps.device))e=eg_gps_request(GPS_STATUS,true,now);
    else
#endif
    e=eg_peripheral_open(ref.manager,&ref.session,d->id,owner,&ref.driver.gnss);
    return e?e:gnss_step(ctx,owner,now,next);
}
static const eg_tool_ops_t gnss_ops={.start=gnss_start,.step=gnss_step,.stop=release,.argument_types={EG_TOOL_VALUE_TEXT,EG_TOOL_VALUE_U32}};
#endif
static const eg_tool_descriptor_t catalog[]={
    EG_REFERENCE_CATALOG_ENTRIES,
    {.id=EG_REF_PERIPHERAL_STATUS,.name="Peripheral Status",.category=EG_TOOL_SENSORS,.required=EG_CAP_PERIPHERALS,.ops=&status_ops},
#ifdef PT_SENSOR
    {.id=EG_REF_SENSOR_READING,.name="Sensor Readings",.category=EG_TOOL_SENSORS,.required=EG_CAP_PERIPHERALS,.ops=&sensor_ops},
#endif
#ifdef PT_GPIO
    {.id=EG_REF_GPIO_CONTROL,.name="GPIO Control",.category=EG_TOOL_SENSORS,.required=EG_CAP_PERIPHERALS,.ops=&gpio_ops},
#endif
#ifdef PT_ANALOG
    {.id=EG_REF_ANALOG_MONITOR,.name="Analog Monitor",.category=EG_TOOL_SENSORS,.required=EG_CAP_PERIPHERALS,.ops=&analog_ops},
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
    {.id=EG_REF_GNSS_STATUS,.name="GNSS Status",.category=EG_TOOL_SENSORS,.required=EG_CAP_PERIPHERALS,.ops=&gnss_ops},
#endif
};
static const uint16_t diag_ids[]={EG_REF_UPTIME,EG_REF_FREE_HEAP EG_DIAG_MEMBER},utility_ids[]={EG_REF_WAIT};
static const uint16_t sensor_ids[]={EG_REF_PERIPHERAL_STATUS,
#ifdef PT_SENSOR
    EG_REF_SENSOR_READING,
#endif
#ifdef PT_GPIO
    EG_REF_GPIO_CONTROL,
#endif
#ifdef PT_ANALOG
    EG_REF_ANALOG_MONITOR,
#endif
#ifdef EG_BUILD_HAS_GNSS_NMEA
    EG_REF_GNSS_STATUS,
#endif
};
static const eg_addon_descriptor_t addons[]={
    {.id=0,.name="Diagnostics",.tools=diag_ids,.count=sizeof(diag_ids)/sizeof(*diag_ids)},
    {.id=1,.name="Utilities",.tools=utility_ids,.count=1},
    {.id=2,.name="Peripherals",.tools=sensor_ids,.count=sizeof(sensor_ids)/sizeof(sensor_ids[0])}
};
const eg_tool_descriptor_t *eg_peripheral_tools_catalog(size_t *count)
{if(count)*count=sizeof(catalog)/sizeof(catalog[0]);return catalog;}
const eg_addon_descriptor_t *eg_peripheral_tools_addons(size_t *count)
{if(count)*count=sizeof(addons)/sizeof(addons[0]);return addons;}
