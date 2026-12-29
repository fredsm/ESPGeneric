#pragma once
#include "eg_management_auth.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { EG_HTTPS_EMPTY,EG_HTTPS_PENDING,EG_HTTPS_RUNNING,EG_HTTPS_DONE,EG_HTTPS_ABANDONED } eg_https_phase_t;
typedef struct {
    uint8_t token[EG_AUTH_TOKEN_BYTES],request[EG_MANAGEMENT_API_REQUEST_MAX],
        response[EG_MANAGEMENT_API_RESPONSE_MAX];
    uint8_t phase,request_len,response_len;
    bool accepting;
} eg_https_exchange_t;
/* Serialized by caller's lock. RUNNING/ABANDONED buffers are owner-only;
 * timeout never clears them until completion. No queue, allocation or I/O. */
void eg_https_exchange_open(eg_https_exchange_t *);
bool eg_https_exchange_offer(eg_https_exchange_t *,const uint8_t *,const uint8_t *,size_t);
bool eg_https_exchange_take(eg_https_exchange_t *);
void eg_https_exchange_complete(eg_https_exchange_t *,size_t);
bool eg_https_exchange_collect(eg_https_exchange_t *,uint8_t *,size_t *);
void eg_https_exchange_timeout(eg_https_exchange_t *);
bool eg_https_exchange_close(eg_https_exchange_t *);
#ifdef __cplusplus
}
#endif
