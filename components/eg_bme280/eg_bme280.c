#include "eg_bme280.h"
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_bme280_t)<=136,"BME280 session budget");
#endif
#define DELAY_US UINT64_C(35000)
static uint16_t u16(const uint8_t *b){return (uint16_t)((uint16_t)b[1]<<8|b[0]);}
static int16_t s16(const uint8_t *b)
{
    uint16_t v=u16(b);return (int16_t)(v<32768u?(int32_t)v:(int32_t)v-65536);
}
static int16_t s12(unsigned v){return (int16_t)(v<2048u?(int)v:(int)v-4096);}
static int32_t u20(const uint8_t *b){return ((int32_t)b[0]<<12)|((int32_t)b[1]<<4)|(b[2]>>4);}

esp_err_t eg_bme280_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_bme280_t *s=context;if(!s)return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_sensor_attach(&s->io,d,owner,"sensor-bme280",0x76,0x77);
    if(e)return e;
    uint8_t id=0,status=0,mode=0;
    e=eg_sensor_reg_read(&s->io,0xd0,&id,1);
    if(!e && id!=0x60)e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=eg_sensor_reg_read(&s->io,0xf3,&status,1);
    if(!e)e=eg_sensor_reg_read(&s->io,0xf4,&mode,1);
    /* Do not reset a busy sensor or silently modify a normal-mode device. */
    if(!e && ((status&0x09u)||(mode&3u)))e=ESP_ERR_INVALID_STATE;
    if(e)return e;
    uint8_t tp[26],h[7];
    e=eg_sensor_reg_read(&s->io,0x88,tp,sizeof(tp));
    if(!e)e=eg_sensor_reg_read(&s->io,0xe1,h,sizeof(h));
    if(e)return e;
    s->t1=u16(tp);s->t2=s16(tp+2);s->t3=s16(tp+4);
    s->p1=u16(tp+6);s->p2=s16(tp+8);s->p3=s16(tp+10);s->p4=s16(tp+12);
    s->p5=s16(tp+14);s->p6=s16(tp+16);s->p7=s16(tp+18);s->p8=s16(tp+20);s->p9=s16(tp+22);
    s->h1=tp[25];s->h2=s16(h);s->h3=h[2];
    s->h4=s12(((unsigned)h[3]<<4)|(h[4]&15u));
    s->h5=s12(((unsigned)h[5]<<4)|(h[4]>>4));
    s->h6=(int8_t)(h[6]<128u?(int)h[6]:(int)h[6]-256);
    if(!s->t1 || s->t1==UINT16_MAX || !s->p1 || s->p1==UINT16_MAX || !s->t2 || !s->h2)
        return ESP_ERR_INVALID_RESPONSE;
    e=eg_sensor_reg_write(&s->io,0xf5,0); /* no IIR filter, I2C */
    if(!e)e=eg_sensor_reg_write(&s->io,0xf2,1); /* humidity x1; latched by ctrl_meas */
    return e;
}

/* Bosch BME280 data sheet compensation equations, fixed point; use widened
 * arithmetic and reject malformed coefficients before any unsafe operation.
 * t_fine is local, never a global or a stale result from another sensor. */
static bool temperature(const eg_bme280_t *s,int32_t raw,int64_t *fine,int32_t *value)
{
    int64_t x=(raw>>3)-2*(int64_t)s->t1,y=(raw>>4)-(int64_t)s->t1;
    *fine=((x*s->t2)>>11)+((((y*y)>>12)*s->t3)>>14);
    int64_t t=((*fine*5+128)>>8)*10;
    if(t< -40000 || t>85000)return false;
    *value=(int32_t)t;return true;
}
static bool pressure(const eg_bme280_t *s,int32_t raw,int64_t fine,int32_t *value)
{
    const int64_t x=fine-128000;
    int64_t v2=x*x*s->p6+x*s->p5*INT64_C(131072)+s->p4*INT64_C(34359738368);
    int64_t v1=((x*x*s->p3)>>8)+x*s->p2*INT64_C(4096);
    if(__builtin_mul_overflow(INT64_C(140737488355328)+v1,(int64_t)s->p1,&v1))return false;
    v1>>=33;
    if(v1<=0)return false;
    int64_t p=((INT64_C(1048576)-raw)*INT64_C(2147483648))-v2;
    if(p<=0 || __builtin_mul_overflow(p,INT64_C(3125),&p))return false;
    p/=v1;
    /* Bound the uncompensated intermediate before squaring it. */
    if(p<=0 || p>INT64_C(13107200000))return false;
    v1=(s->p9*(p>>13)*(p>>13))>>25;
    v2=(s->p8*p)>>19;
    p=((p+v1+v2)>>8)+s->p7*INT64_C(16);
    int64_t pa=(p+128)>>8;
    if(pa<30000 || pa>110000)return false;
    *value=(int32_t)pa;return true;
}
static bool humidity(const eg_bme280_t *s,int32_t raw,int64_t fine,int32_t *value)
{
    const int64_t t=fine-76800;
    int64_t a=((raw*INT64_C(16384)-s->h4*INT64_C(1048576)-s->h5*t+16384)>>15);
    int64_t b=((((((t*s->h6)>>10)*(((t*s->h3)>>11)+32768))>>10)+2097152)*s->h2+8192)>>14;
    int64_t h=a*b;
    int64_t q=h>>15;
    h-=(((q*q)>>7)*s->h1)>>4;
    if(h<0)h=0;
    if(h>419430400)h=419430400;
    *value=(int32_t)(((h>>12)*1000+512)>>10);
    return true;
}
esp_err_t eg_bme280_read(void *context,eg_measure_kind_t kind,uint64_t now,eg_peripheral_reading_t *out)
{
    eg_bme280_t *s=context;
    if(!s || !out || (kind!=EG_MEASURE_TEMPERATURE_MC && kind!=EG_MEASURE_PRESSURE_PA &&
                       kind!=EG_MEASURE_HUMIDITY_MPCT))return ESP_ERR_INVALID_ARG;
    eg_sensor_phase_t phase;esp_err_t e=eg_sensor_phase(&s->io,kind,now,DELAY_US,out,&phase);
    if(e || phase==EG_SENSOR_WAIT)return e;
    if(phase==EG_SENSOR_START){
        uint8_t status=0;
        e=eg_sensor_reg_read(&s->io,0xf3,&status,1);
        if(!e && (status&0x09u))e=ESP_ERR_INVALID_STATE;
        if(!e)e=eg_sensor_reg_write(&s->io,0xf4,0x25); /* x1 T/P, forced conversion */
        if(!e)eg_sensor_started(&s->io,kind,now,DELAY_US,out);
        return e;
    }
    /* Burst-read configuration/status: avoid treating a valid midscale raw
     * ADC value as the skipped-channel sentinel. A reset or ignored forced
     * command instead fails the readback of oversampling or sleep mode. */
    uint8_t cfg[3],data[8];e=eg_sensor_reg_read(&s->io,0xf2,cfg,sizeof(cfg));
    if(!e && ((cfg[0]&7u)!=1u || (cfg[1]&0x09u) || cfg[2]!=0x24u))
        e=ESP_ERR_INVALID_RESPONSE;
    if(!e)e=eg_sensor_reg_read(&s->io,0xf7,data,sizeof(data));
    if(e)return e;
    int32_t p=u20(data),t=u20(data+3),h=((int32_t)data[6]<<8)|data[7];
    if(t==0 || t==0xfffff || p==0 || p==0xfffff)return ESP_ERR_INVALID_RESPONSE;
    int64_t fine;int32_t value;
    if(!temperature(s,t,&fine,&value))return ESP_ERR_INVALID_RESPONSE;
    if(kind==EG_MEASURE_PRESSURE_PA && !pressure(s,p,fine,&value))return ESP_ERR_INVALID_RESPONSE;
    if(kind==EG_MEASURE_HUMIDITY_MPCT && !humidity(s,h,fine,&value))return ESP_ERR_INVALID_RESPONSE;
    out->value=value;out->valid=true;return ESP_OK;
}
esp_err_t eg_bme280_close(void *context)
{
    eg_bme280_t *s=context;return eg_sensor_detach(s?&s->io:NULL);
}
