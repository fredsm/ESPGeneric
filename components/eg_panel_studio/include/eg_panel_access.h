#pragma once
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* One UI owner. A transport must also verify peer and token on every request. */
enum {P_END,P_ISSUE,P_PAIR,P_READ,P_ACTIVITY,P_VIEW,P_CONTROL,P_TAKEOVER,
      P_HIDE,P_EXTEND,P_MANAGER,P_STATE,P_REMAIN,P_IDLE,P_RESUME};
unsigned eg_panel_access(unsigned op,uint32_t ms,unsigned arg,const char *ticket);
#ifdef __cplusplus
}
#endif
