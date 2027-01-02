// Port of Callisto panel API pairing and rollover cases, 38e51cb.
#include "eg_panel_access.h"
#include <cassert>
#include <cstring>
int main(){
    char ticket[65]={};
    memset(ticket,'a',64);
    uint32_t t=UINT32_MAX-5000;
    auto call=[&](unsigned op,unsigned arg=0){return eg_panel_access(op,t,arg,ticket);};
    assert(!call(P_READ));
    assert(call(P_ISSUE,1));
    t+=60000;
    assert(!call(P_PAIR));
    assert(call(P_ISSUE));
    ticket[3]='b';
    assert(!call(P_PAIR));
    ticket[3]='a';
    assert(call(P_PAIR) && !call(P_PAIR));
    assert(call(P_VIEW) && !call(P_CONTROL));
    assert(!call(P_MANAGER) && call(P_STATE)==5);
    assert(call(P_END) && !call(P_READ));
    assert(call(P_ISSUE,1) && call(P_PAIR,3));
    assert(!call(P_CONTROL) && call(P_VIEW) && call(P_CONTROL));
    assert(call(P_STATE)==15);
    assert(call(P_TAKEOVER) && call(P_STATE)==7);
    assert(call(P_HIDE) && call(P_STATE)==3);
    assert(call(P_REMAIN)==3600000);
    t+=900000;
    assert(!call(P_ACTIVITY) && call(P_STATE)==16);
    assert(call(P_RESUME) && call(P_STATE)==3);
    assert(call(P_EXTEND));
    t+=4500000;
    assert(!call(P_STATE) && !call(P_RESUME));
}
