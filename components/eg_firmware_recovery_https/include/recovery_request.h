#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define EG_REC_URL_MAX 220u
#define EG_REC_REQ_KEY "net_req_v1"
#define EG_REC_WIFI_KEY "net_wifi_v1"
#define EG_REC_NET_NS "eg_rec"
/* Fixed byte-only records with no pointer, padding or secret in the request. */
typedef struct {uint8_t magic[4],manifest[148];char base[EG_REC_URL_MAX+1];} eg_rec_request_t;
typedef struct {uint8_t ssid_len,pass_len,ssid[32],password[63];} eg_rec_wifi_t;
_Static_assert(sizeof(eg_rec_request_t)==373,"network recovery request size");
_Static_assert(sizeof(eg_rec_wifi_t)==97,"network recovery profile size");
bool eg_firmware_update_url_valid(const char *);
bool eg_rec_request_valid(const eg_rec_request_t *);
bool eg_rec_wifi_valid(const eg_rec_wifi_t *);
bool eg_rec_wifi_parse(const char *,eg_rec_wifi_t *);
void eg_rec_wipe(void *,size_t);
