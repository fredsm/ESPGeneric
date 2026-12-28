#include "eg_bh1750.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_bh1750_t)<=96,"BH1750 session budget");
#endif
#define DELAY_US UINT64_C(205000) /* 180ms maximum conversion plus transfer margin */
static esp_err_t command(eg_bh1750_t *s,uint8_t cmd)
{
    return eg_i2c_write(&s->io.device,&cmd,1,EG_SENSOR_WAIT_MS);
}
esp_err_t eg_bh1750_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_bh1750_t *s=context;if(!s)return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_sensor_attach(&s->io,d,owner,"sensor-bh1750",0x23,0x5c);
    if(e)return e;
    /* Select the nominal MTreg 69, then leave the device powered down. */
    s->needs_powerdown=true;
    e=command(s,0x01);
    if(!e)e=command(s,0x42);
    if(!e)e=command(s,0x65);
    esp_err_t down=command(s,0x00);
    if(!down)s->needs_powerdown=false;
    return e?e:down;
}
esp_err_t eg_bh1750_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_bh1750_t *s=context;
    if(!s || !out || kind!=EG_MEASURE_LIGHT_MLUX)return ESP_ERR_INVALID_ARG;
    eg_sensor_phase_t phase;esp_err_t e=eg_sensor_phase(&s->io,kind,now,DELAY_US,out,&phase);
    if(e || phase==EG_SENSOR_WAIT)return e;
    if(phase==EG_SENSOR_START){
        e=command(s,0x20); /* one-time high resolution; automatic power-down */
        if(!e)eg_sensor_started(&s->io,kind,now,DELAY_US,out);
        return e;
    }
    uint8_t data[2];e=eg_i2c_read(&s->io.device,data,sizeof(data),EG_SENSOR_WAIT_MS);
    if(e)return e;
    uint32_t raw=((uint32_t)data[0]<<8)|data[1];
    if(raw==0xffffu)return ESP_ERR_INVALID_RESPONSE; /* saturated, not a precise lux reading */
    out->value=(int32_t)((raw*2500u+1u)/3u);out->valid=true;return ESP_OK;
}
esp_err_t eg_bh1750_close(void *context)
{
    eg_bh1750_t *s=context;
    if(s && s->needs_powerdown){
        esp_err_t e=command(s,0x00);if(e)return e;s->needs_powerdown=false;
    }
    return eg_sensor_detach(s?&s->io:NULL);
}
