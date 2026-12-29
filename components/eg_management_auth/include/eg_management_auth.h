#pragma once
#include "eg_management_api.h"
#include "eg_auth_store.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_AUTH_TOKEN_BYTES 32
typedef struct {
    eg_auth_store_t store;
    bool initialized;
} eg_management_auth_t;
typedef enum { EG_AUTH_CHANNEL_UNVERIFIED=0, EG_AUTH_CHANNEL_TLS=1 } eg_auth_channel_t;
/* Single owner task, trusted firmware calls only. No network listener.
 * Init loads the verifier and policy; provisioning/revocation are NOT API
 * operations. Trusted local provisioner supplies externally CSPRNG-generated
 * 32-byte token (not a password/PIN); caller owns and clears token. No
 * fallback/default secret, no device RNG or radio activation. Persist only
 * SHA-256 verifier and remote masks, no raw token. */
void eg_management_auth_init(eg_management_auth_t *);
void eg_management_auth_stop(eg_management_auth_t *);
eg_config_save_result_t eg_management_auth_provision(eg_management_auth_t *,eg_management_t *,
    const eg_config_state_t *,const uint8_t *token,size_t,uint16_t read_groups,uint16_t write_groups);
eg_config_save_result_t eg_management_auth_revoke(eg_management_auth_t *,eg_management_t *,
    const eg_config_state_t *);
/* Trusted future TLS transport attests encrypted, server-authenticated
 * channel and supplies the exact raw credential on each request. No
 * unauthenticated responses, sessions, asynchronous pending work, or local
 * policy changes. Remote masks intersect existing owner policy. Check reply
 * capacity before any dispatch. Single synchronous submit/pump/query only.
 * Callers must not pass overlapping context/credential/request/reply buffers.
 * Return code and bounded v1 reply; no reply when unauthenticated. */
eg_management_code_t eg_management_auth_execute(eg_management_auth_t *,eg_management_t *,
    eg_auth_channel_t,const uint8_t *token,size_t token_length,
    const uint8_t *request,size_t request_length,uint8_t *reply,size_t capacity,size_t *written);
#ifdef __cplusplus
}
#endif
