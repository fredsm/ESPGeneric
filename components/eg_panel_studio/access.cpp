/* Portable Callisto 38e51cb clocks and tickets. See simulator/CALLISTO-LICENSE.txt. */
#include "eg_panel_access.h"
#include "callisto/panel_session.h"
#include "callisto/panel_pairing.h"
#include <cstring>

extern "C" unsigned eg_panel_access(unsigned op,uint32_t ms,unsigned arg,const char *ticket){
    static PanelPairing pairing;
    static PanelSessionClock clock;
    static bool active,manager,view,control,paused;
    if(active && !clock.remaining(ms))active=view=control=false;
    if(active && !clock.idle(ms)){paused=true;view=control=false;}
    switch(op){
    case P_END: pairing.revoke();active=manager=view=control=paused=false;return 1;
    case P_ISSUE:
        if(!ticket || strlen(ticket)!=64)return 0;
        active=view=control=paused=false;manager=arg&1;
        pairing.issue(ticket,ms);return 1;
    case P_PAIR:
        if(!ticket || !pairing.consume(ticket,strlen(ticket),ms))return 0;
        clock.start(ms,arg&1?60:30,arg&2?15:5);active=true;return 1;
    case P_STATE:return active?(paused?16u:1u|(manager?2u:0u)|(view?4u:0u)|(control?8u:0u)):0u;
    case P_REMAIN:return active?clock.remaining(ms):pairing.remaining(ms);
    case P_IDLE:return active?clock.idle(ms):0;
    case P_RESUME:if(!active || !paused || !clock.resume(ms))return 0;paused=false;return 1;
    case P_HIDE:view=control=false;return 1;
    case P_TAKEOVER:control=false;return 1;
    default:break;
    }
    if(!active || paused)return 0;
    switch(op){
    case P_READ:return 1;
    case P_ACTIVITY:return clock.activity(ms);
    case P_VIEW:view=true;return 1;
    case P_CONTROL:control=view && manager;return control;
    case P_MANAGER:return manager;
    case P_EXTEND:return clock.extend(ms,true);
    default:return 0;
    }
}
