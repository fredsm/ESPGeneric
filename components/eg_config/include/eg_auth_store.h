#pragma once
#include "eg_config.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_AUTH_DIGEST_BYTES 32
#define EG_AUTH_GROUP_MASK UINT16_C(0xff)
#define EG_AUTH_WIRE_SIZE 40
typedef struct {
    uint8_t digest[EG_AUTH_DIGEST_BYTES]; /* verifier only, never raw token */
    uint16_t read_groups,write_groups;
} eg_auth_record_t;
typedef struct {
    eg_auth_record_t value;
    eg_config_status_t status;
    int32_t error;
} eg_auth_store_t;
/* Dedicated versioned record in the existing eg_config partition.
 * No group bits outside v1, writes subset reads; all-zero is revoked.
 * No implicit writes/erase; invalid/unsupported/unavailable fail closed. */
bool eg_auth_record_valid(const eg_auth_record_t *);
void eg_auth_store_load(eg_auth_store_t *);
eg_config_save_result_t eg_auth_store_save(eg_auth_store_t *,const eg_config_state_t *,
    const eg_auth_record_t *);
#ifdef __cplusplus
}
#endif
