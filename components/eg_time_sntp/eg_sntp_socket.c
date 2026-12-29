#include "eg_time_sntp.h"
#include "esp_random.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <errno.h>
#include <fcntl.h>
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_sntp_query_t)<=48,"SNTP caller-owned state budget");
#endif
static esp_err_t finish(eg_sntp_query_t *q,esp_err_t code)
{
    if(lwip_close(q->fd)!=0){q->quarantined=true;return ESP_FAIL;}
    *q=(eg_sntp_query_t){0};return code;
}
static bool route(eg_network_t *net,eg_net_status_t *s)
{
    uint8_t preferred,observed;
    return net&&eg_net_route(net,&preferred,&observed)==ESP_OK&&observed!=EG_NET_NONE&&
        eg_net_status(net,observed,s)==ESP_OK&&s->state==EG_NET_IP&&s->ip.ip.addr!=0;
}
esp_err_t eg_sntp_start(eg_sntp_query_t *q,eg_network_t *net,uint32_t server,uint64_t now)
{
    if(!q||!net||!server)return ESP_ERR_INVALID_ARG;
    uint32_t host=ntohl(server);
    if((host>>24)==0||(host>>24)>=224)return ESP_ERR_INVALID_ARG;
    if(q->active||q->quarantined)return ESP_ERR_INVALID_STATE;
    eg_net_status_t s;if(!route(net,&s))return ESP_ERR_INVALID_STATE;
    int fd=lwip_socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0)return ESP_FAIL;
    uint64_t nonce=((uint64_t)esp_random()<<32)|esp_random();if(!nonce)nonce=1;
    *q=(eg_sntp_query_t){.network=net,.started_us=now,.nonce=nonce,.generation=s.generation,
        .local_ip=s.ip.ip.addr,.fd=fd,.kind=s.kind,.active=true};
    struct sockaddr_in local={0},remote={0};
    local.sin_family=AF_INET;local.sin_addr.s_addr=q->local_ip;
    remote.sin_family=AF_INET;remote.sin_port=htons(123);remote.sin_addr.s_addr=server;
    if(lwip_fcntl(fd,F_SETFL,O_NONBLOCK)<0||
       lwip_bind(fd,(struct sockaddr *)&local,sizeof(local))<0||
       lwip_connect(fd,(struct sockaddr *)&remote,sizeof(remote))<0)return finish(q,ESP_FAIL);
    uint8_t packet[EG_SNTP_PACKET_BYTES];eg_sntp_request(nonce,packet);
    if(lwip_send(fd,packet,sizeof(packet),0)!=(int)sizeof(packet))return finish(q,ESP_FAIL);
    return ESP_OK;
}
esp_err_t eg_sntp_poll(eg_sntp_query_t *q,uint64_t now,eg_time_sample_t *out)
{
    if(!out)return ESP_ERR_INVALID_ARG;
    *out=(eg_time_sample_t){0};
    if(!q||!q->active||q->quarantined)return ESP_ERR_INVALID_STATE;
    if(now<q->started_us||now-q->started_us>=EG_TIME_SAMPLE_MAX_AGE_US)return finish(q,ESP_ERR_TIMEOUT);
    eg_net_status_t s;
    if(!route(q->network,&s)||s.kind!=q->kind||s.generation!=q->generation||s.ip.ip.addr!=q->local_ip)
        return finish(q,ESP_ERR_INVALID_STATE);
    uint8_t packet[EG_SNTP_PACKET_BYTES+1];
    int n=lwip_recv(q->fd,packet,sizeof(packet),0);
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return ESP_ERR_NOT_FOUND; /* pending */
    eg_time_sample_t sample;
    esp_err_t e=n<0?ESP_FAIL:eg_sntp_decode(packet,(size_t)n,q->nonce,now,&sample);
    e=finish(q,e);if(!e)*out=sample;return e;
}
esp_err_t eg_sntp_cancel(eg_sntp_query_t *q)
{
    if(!q)return ESP_ERR_INVALID_ARG;
    if(q->quarantined)return ESP_ERR_INVALID_STATE;
    return q->active?finish(q,ESP_OK):ESP_OK;
}
