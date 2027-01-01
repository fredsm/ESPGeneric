#pragma once
#include "eg_lock.h"
enum { EG_WIFI=1, EG_MAPS=2, EG_ADDON=4, EG_PANEL=8 };
/* Bind trusted callers in firmware. Never dispatch untrusted tool IDs. */
typedef struct {
    uint32_t id,epoch;
    unsigned consumer;
    const char *origin;
    bool (*enabled)(unsigned);
    bool (*consume)(const char *,const char *);
} eg_use_t;
bool eg_vault_use(const eg_use_t *);
void eg_permit(void);
