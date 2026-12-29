#pragma once
#include <stdint.h>
static inline uint32_t ntohl(uint32_t v){return (v>>24)|((v>>8)&0xff00u)|((v<<8)&0xff0000u)|(v<<24);}
static inline uint16_t htons(uint16_t v){return (uint16_t)((v>>8)|(v<<8));}
