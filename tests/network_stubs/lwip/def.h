#pragma once
#include <stdint.h>
/* Host-independent network byte order without POSIX headers or Winsock linkage. */
static inline uint32_t lwip_htonl(uint32_t n)
{
    const uint16_t one=1;
    if(*(const uint8_t *)&one)
        return ((n & UINT32_C(0xff)) << 24) | ((n & UINT32_C(0xff00)) << 8) |
               ((n & UINT32_C(0xff0000)) >> 8) | (n >> 24);
    return n;
}
#define lwip_ntohl lwip_htonl
