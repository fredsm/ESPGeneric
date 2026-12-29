#pragma once
#include "eg_management.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Explicit trusted physical console read, no policy changes or write
 * dispatch. Supports only catalog reads with no request bytes. Uses the
 * existing single request slot; never drains somebody else's request.
 * Returns terminal code; output zeroed on admission failure. */
eg_management_code_t eg_management_local_read(eg_management_t *,const char *name,
                                               eg_management_result_t *);
#ifdef __cplusplus
}
#endif
