#pragma once
#include "eg_time.h"
#include "eg_network.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_SNTP_PACKET_BYTES 48
typedef struct {
    eg_network_t *network;
    uint64_t started_us,nonce;
    uint32_t generation,local_ip;
    int fd;
    uint8_t kind;
    bool active,quarantined;
} eg_sntp_query_t;
/* Caller owns an already-ready uplink lease throughout. Numeric IPv4
 * server (network byte order), one datagram, nonblocking owner polling.
 * No DNS, association, retries, auto clock change, task or periodic sync. */
esp_err_t eg_sntp_start(eg_sntp_query_t *,eg_network_t *,uint32_t server_ipv4,uint64_t now);
esp_err_t eg_sntp_poll(eg_sntp_query_t *,uint64_t now,eg_time_sample_t *);
esp_err_t eg_sntp_cancel(eg_sntp_query_t *);
/* Pure packet helpers: explicit random transmit nonce, reply must echo it.
 * Epoch era is uniquely resolved inside service's 2000-2099 window.
 * SNTP is unauthenticated; this is NOT proof of trusted server identity. */
void eg_sntp_request(uint64_t nonce,uint8_t packet[EG_SNTP_PACKET_BYTES]);
esp_err_t eg_sntp_decode(const uint8_t *,size_t,uint64_t nonce,uint64_t received_us,eg_time_sample_t *);
#ifdef __cplusplus
}
#endif
