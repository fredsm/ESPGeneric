#pragma once
#include "eg_vault.h"
#include <string.h>

/* Trusted local adapter only. The caller supplies its configured HTTPS
 * origin and authorization epoch. No credential is returned to the UI. */
static inline bool eg_panel_vault_use(uint32_t id,uint32_t epoch,const char *origin,
        bool (*enabled)(unsigned),bool (*consume)(const char *,const char *)){
    if(!origin || strncmp(origin,"https://",8) || !origin[8] ||
       strpbrk(origin+8,"/?#@ \t\r\n"))return false;
    const eg_use_t request={id,epoch,EG_PANEL,origin,enabled,consume};
    return eg_vault_use(&request);
}
