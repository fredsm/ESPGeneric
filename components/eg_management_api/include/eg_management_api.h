#pragma once
#include "eg_management.h"
#ifdef __cplusplus
extern "C" {
#endif
#define EG_MANAGEMENT_API_VERSION 1
#define EG_MANAGEMENT_API_REQUEST_HEADER 4
#define EG_MANAGEMENT_API_RESPONSE_HEADER 9
#define EG_MANAGEMENT_API_REQUEST_MAX (EG_MANAGEMENT_API_REQUEST_HEADER+EG_MANAGEMENT_BYTES)
#define EG_MANAGEMENT_API_RESPONSE_MAX (EG_MANAGEMENT_API_RESPONSE_HEADER+EG_MANAGEMENT_BYTES)
typedef struct {
    const uint8_t *data; /* borrowed until dispatch */
    uint16_t operation;
    uint8_t length;
} eg_management_api_request_t;
/* v1 request [version, op LE16, length, payload]; strict exact size.
 * Reply [version, code, op LE16, native error LE32, length, payload].
 * No in-memory struct layout, access policy, token, or transport exposure.
 * Codecs never dispatch. Output/request buffers must not alias state.
 * Failure clears the returned length (not caller-owned buffer contents). */
bool eg_management_api_decode(const uint8_t *,size_t,eg_management_api_request_t *);
bool eg_management_api_encode(uint16_t operation,eg_management_code_t,esp_err_t,
    const uint8_t *payload,size_t length,uint8_t *reply,size_t capacity,size_t *written);
#ifdef __cplusplus
}
#endif
