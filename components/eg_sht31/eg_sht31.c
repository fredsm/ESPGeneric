#include "eg_sht31.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_sht31_t)<=96,"SHT31 session budget");
#endif
#define DELAY_US UINT64_C(40000) /* 15ms maximum conversion plus transfer margin */
static uint8_t crc(const uint8_t *data)
{
    uint8_t c=0xff;
    for(unsigned i=0;i<2;++i){
        c^=data[i];
        for(unsigned j=0;j<8;++j)c=(uint8_t)((c&0x80u)?((unsigned)c<<1)^0x31u:(unsigned)c<<1);
    }
    return c;
}
esp_err_t eg_sht31_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_sht31_t *s=context;
    if(!s)return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_sensor_attach(&s->io,d,owner,"sensor-sht31",0x44,0x45);
    if(e)return e;
    /* Status command and CRC provide a non-destructive transport check. */
    const uint8_t cmd[]={0xf3,0x2d};uint8_t status[3];
    e=eg_i2c_write_read(&s->io.device,cmd,2,status,3,EG_SENSOR_WAIT_MS);
    if(!e && crc(status)!=status[2])e=ESP_ERR_INVALID_RESPONSE;
    if(!e && (status[0]&0x20u))e=ESP_ERR_INVALID_STATE; /* do not sample while heater is active */
    return e;
}
esp_err_t eg_sht31_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_sht31_t *s=context;
    if(!s || !out || (kind!=EG_MEASURE_TEMPERATURE_MC && kind!=EG_MEASURE_HUMIDITY_MPCT))return ESP_ERR_INVALID_ARG;
    eg_sensor_phase_t phase;esp_err_t e=eg_sensor_phase(&s->io,kind,now,DELAY_US,out,&phase);
    if(e || phase==EG_SENSOR_WAIT)return e;
    if(phase==EG_SENSOR_START){
        const uint8_t cmd[]={0x24,0x00};
        e=eg_i2c_write(&s->io.device,cmd,2,EG_SENSOR_WAIT_MS);
        if(!e)eg_sensor_started(&s->io,kind,now,DELAY_US,out);
        return e;
    }
    uint8_t data[6];e=eg_i2c_read(&s->io.device,data,sizeof(data),EG_SENSOR_WAIT_MS);
    if(e)return e;
    if(crc(data)!=data[2] || crc(data+3)!=data[5])return ESP_ERR_INVALID_RESPONSE;
    uint32_t raw=kind==EG_MEASURE_TEMPERATURE_MC?((uint32_t)data[0]<<8)|data[1]:((uint32_t)data[3]<<8)|data[4];
    int32_t value=kind==EG_MEASURE_TEMPERATURE_MC?
        (int32_t)((raw*UINT64_C(175000)+32767)/65535)-45000:
        (int32_t)((raw*UINT64_C(100000)+32767)/65535);
    if(kind==EG_MEASURE_TEMPERATURE_MC && (value< -40000 || value>125000))return ESP_ERR_INVALID_RESPONSE;
    out->value=value;out->valid=true;return ESP_OK;
}
esp_err_t eg_sht31_close(void *context)
{
    eg_sht31_t *s=context;return eg_sensor_detach(s?&s->io:NULL);
}
