#include "eg_time_sntp.h"
#include <string.h>
static uint64_t get64(const uint8_t *p)
{uint64_t v=0;for(unsigned i=0;i<8;++i)v=(v<<8)|p[i];return v;}
void eg_sntp_request(uint64_t nonce,uint8_t packet[EG_SNTP_PACKET_BYTES])
{
    if(!packet)return;
    memset(packet,0,EG_SNTP_PACKET_BYTES);packet[0]=0x23; /* VN4 client */
    for(unsigned i=0;i<8;++i)packet[40+i]=(uint8_t)(nonce>>(56-8*i));
}
static bool epoch(uint64_t stamp,uint64_t *out)
{
    if(!stamp)return false;
    uint64_t seconds=stamp>>32;
    if(seconds<UINT64_C(3155673600))seconds+=UINT64_C(4294967296);
    uint64_t time=(seconds-UINT64_C(2208988800))*1000000+(((stamp&UINT32_MAX)*1000000)>>32);
    if(time<EG_TIME_MIN_US||time>=EG_TIME_END_US)return false;
    *out=time;return true;
}
esp_err_t eg_sntp_decode(const uint8_t *p,size_t n,uint64_t nonce,uint64_t now,eg_time_sample_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_time_sample_t){0};
    if(!p||n!=EG_SNTP_PACKET_BYTES||!nonce)return ESP_ERR_INVALID_ARG;
    unsigned version=(p[0]>>3)&7;
    if((p[0]>>6)==3||(version!=3&&version!=4)||(p[0]&7)!=4||!p[1]||p[1]>15||
       get64(p+24)!=nonce)return ESP_ERR_INVALID_RESPONSE;
    uint64_t received,transmit;
    if(!epoch(get64(p+32),&received)||!epoch(get64(p+40),&transmit)||
       transmit<received||transmit-received>EG_TIME_SAMPLE_MAX_AGE_US)return ESP_ERR_INVALID_RESPONSE;
    /* Receipt-time estimate; no unsupported accuracy or server trust claim. */
    *out=(eg_time_sample_t){.epoch_us=transmit,.sampled_us=now,.source=EG_TIME_SNTP};return ESP_OK;
}
