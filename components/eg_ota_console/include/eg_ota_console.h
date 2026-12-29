#pragma once
#include "eg_ota_management.h"
/* Physical console only. Restart is armed, not performed; owner checks
 * selected state again after clean console exit, then shuts down managers. */
bool eg_ota_console_line(char *,eg_management_t *,const eg_ota_management_t *,bool *restart);
