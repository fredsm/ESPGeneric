#include "eg_gnss.h"
#include <string.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_gnss_t)<=256,"GNSS context budget");
#endif
typedef eg_gnss_t stream_t;
#include "stream.inc"
esp_err_t eg_gnss_open(void *context,const eg_board_device_t *d,uint8_t owner)
{
    eg_gnss_t *s=context;
    if(!s||!s->resources||!d||!d->peripheral||d->kind!=EG_BOARD_UART||
       eg_board_find_device(d->id)!=d||strcmp(d->driver,"gnss-nmea"))return ESP_ERR_INVALID_ARG;
    size_t count;const eg_board_interface_t *i=eg_board_interfaces(&count);
    if(!i||d->interface_index>=count)return ESP_ERR_INVALID_ARG;
    i+=d->interface_index;
    if(i->kind!=EG_BOARD_UART||i->pins.uart.tx!=EG_BOARD_NO_PIN||i->pins.uart.rx==EG_BOARD_NO_PIN||
       i->rate<4800||i->rate>115200)return ESP_ERR_INVALID_ARG;
    esp_err_t e=eg_uart_open(&s->uart,s->resources,owner,d->id,"gnss-nmea");
    if(!e){invalidate(s);s->length=0;s->polled=false;s->draining=true;}
    return e;
}
esp_err_t eg_gnss_poll(eg_gnss_t *s,uint64_t now)
{
    if(!s||s->uart.driver.state!=EG_DRIVER_ACTIVE)return ESP_ERR_INVALID_STATE;
    if(s->polled&&now<s->last_poll){invalidate(s);s->length=0;s->draining=true;return ESP_ERR_INVALID_ARG;}
    if(!s->polled||now-s->last_poll>EG_GNSS_POLL_MAX_GAP_US){invalidate(s);s->length=0;s->draining=true;}
    s->polled=true;s->last_poll=now;
    uint8_t bytes[EG_UART_MAX_TRANSFER];size_t received=0;
    esp_err_t e=eg_uart_read(&s->uart,bytes,sizeof(bytes),&received,0);
    if(e&&e!=ESP_ERR_TIMEOUT){invalidate(s);s->length=0;s->draining=true;return e;}
    /* A full chunk may be an old backlog. Discard until a short/empty
     * nonblocking read establishes that the ring has caught up. */
    if(received==sizeof(bytes)){invalidate(s);s->length=0;s->draining=true;return ESP_OK;}
    if(s->draining){s->draining=false;return ESP_OK;}
    for(size_t i=0;i<received;++i)consume(s,bytes[i],now);
    return ESP_OK;
}
esp_err_t eg_gnss_snapshot(const eg_gnss_t *s,uint64_t now,eg_gnss_fix_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_gnss_fix_t){0};
    if(!s||s->uart.driver.state!=EG_DRIVER_ACTIVE)return ESP_ERR_INVALID_STATE;
    return stream_snapshot(s,now,out);
}
esp_err_t eg_gnss_close(void *context)
{
    eg_gnss_t *s=context;if(!s)return ESP_OK;
    invalidate(s);s->length=0;s->polled=false;s->draining=true;
    return eg_uart_close(&s->uart);
}
