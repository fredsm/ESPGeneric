#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define EG_REC_MANIFEST_BYTES 148u
#define EG_REC_SIGNED_BYTES 84u
#define EG_REC_CHUNK 1024u
typedef struct {uint32_t bytes;uint16_t version[3];} eg_rec_info_t;
bool eg_rec_version(const char *s,size_t n,uint16_t out[3]);
bool eg_rec_parse(const uint8_t *m,size_t n,const uint8_t compatibility[32],eg_rec_info_t *out);
bool eg_rec_admit(const uint8_t *candidate,const eg_rec_info_t *info,
                  const uint16_t minimum[3],const uint8_t *checkpoint);
