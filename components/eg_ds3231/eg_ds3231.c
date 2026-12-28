#include "eg_ds3231.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_ds3231_t)<=96,"DS3231 context budget");
#endif
static bool bcd(uint8_t v,uint8_t *out)
{
    if((v&15)>9 || (v>>4)>9)return false;
    *out=(uint8_t)((v>>4)*10+(v&15));return true;
}
esp_err_t eg_ds3231_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_ds3231_t *s=context;if(!s)return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_sensor_attach(&s->io,d,owner,"rtc-ds3231",0x68,0x68);
    if(e)return e;
    /* No chip-ID register. Check reserved status bits; OSF may be set on
     * a newly powered device, so open permits diagnostics, not valid time. */
    uint8_t status=0;e=eg_sensor_reg_read(&s->io,0x0f,&status,1);
    return e?e:(status&0x70)?ESP_ERR_INVALID_RESPONSE:ESP_OK;
}
esp_err_t eg_ds3231_read(eg_ds3231_t *s,eg_utc_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_utc_t){0};
    if(!s || s->io.device.driver.state!=EG_DRIVER_ACTIVE)return ESP_ERR_INVALID_STATE;
    uint8_t t[7],control[2],year=0;
    esp_err_t e=eg_sensor_reg_read(&s->io,0,t,sizeof(t));
    if(!e)e=eg_sensor_reg_read(&s->io,0x0e,control,sizeof(control));
    if(e)return e;
    /* DS3231 snapshots the calendar on START, so one burst is coherent.
     * Do not report a stopped oscillator or battery-disabled oscillator. */
    if((control[0]&0x80) || (control[1]&0xf0))return ESP_ERR_INVALID_RESPONSE;
    eg_utc_t u={0};
    if((t[0]&0x80)||(t[1]&0x80)||(t[2]&0x80)||t[3]<1||t[3]>7||
       (t[4]&0xc0)||(t[5]&0xe0))return ESP_ERR_INVALID_RESPONSE;
    if(!bcd(t[0],&u.second)||!bcd(t[1],&u.minute)||!bcd(t[4],&u.day)||
       !bcd(t[5],&u.month)||!bcd(t[6],&year))return ESP_ERR_INVALID_RESPONSE;
    if(t[2]&0x40){
        if(!bcd(t[2]&0x1f,&u.hour)||u.hour<1||u.hour>12)return ESP_ERR_INVALID_RESPONSE;
        u.hour=(uint8_t)(u.hour%12+((t[2]&0x20)?12:0));
    }else if(!bcd(t[2],&u.hour))return ESP_ERR_INVALID_RESPONSE;
    u.year=(uint16_t)(2000+year);
    if(!eg_utc_valid(&u))return ESP_ERR_INVALID_RESPONSE;
    *out=u;return ESP_OK;
}
esp_err_t eg_ds3231_close(void *context)
{
    eg_ds3231_t *s=context;return s?eg_sensor_detach(&s->io):ESP_OK;
}
