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

/* Checkpoint storage is atomic: a legacy/current-only manifest or a pair
 * (high-water manifest, exact authenticated previous backup manifest). */
typedef struct {uint8_t current[EG_REC_MANIFEST_BYTES],previous[EG_REC_MANIFEST_BYTES];} eg_rec_checkpoint_t;
_Static_assert(sizeof(eg_rec_checkpoint_t)==2*EG_REC_MANIFEST_BYTES,"checkpoint wire size");
bool eg_rec_exact(const uint8_t *a,const uint8_t *b);
bool eg_rec_restore_admit(const uint8_t *candidate,const eg_rec_info_t *info,
                         const uint16_t minimum[3],const eg_rec_checkpoint_t *state,size_t len);
