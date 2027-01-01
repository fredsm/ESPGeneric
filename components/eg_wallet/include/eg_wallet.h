#pragma once
#include "eg_lock.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {unsigned width,height,scale;uint8_t *bits;} eg_symbol_t;
extern const char *const eg_formats[14];
bool eg_wallet_encode(eg_symbol_t *,const eg_record_t *,unsigned,unsigned);
int eg_catima(char *,eg_record_t *,unsigned,unsigned *);
void eg_wallet_free(eg_symbol_t *);
#ifdef __cplusplus
}
#endif
