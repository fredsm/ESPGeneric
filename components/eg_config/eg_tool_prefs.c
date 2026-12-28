#include "eg_tool_prefs.h"
eg_tool_prefs_t eg_tool_prefs_defaults(void){return (eg_tool_prefs_t){0};}
bool eg_tool_prefs_valid(eg_tool_prefs_t v)
{
    return (!v.columns && !v.rows) || (v.columns && v.rows && v.columns<=6 && v.rows<=6);
}
bool eg_tool_prefs_encode(eg_tool_prefs_t v,uint8_t wire[EG_TOOL_PREFS_WIRE_SIZE])
{
    if(!wire || !eg_tool_prefs_valid(v))return false;
    wire[0]='E';wire[1]='T';wire[2]=1;wire[3]=EG_TOOL_PREFS_WIRE_SIZE;
    for(unsigned i=0;i<4;i++)wire[4+i]=(uint8_t)(v.disabled_addons>>(8u*i));
    wire[8]=v.columns;wire[9]=v.rows;wire[10]=wire[11]=0;
    return true;
}
eg_config_status_t eg_tool_prefs_decode(const uint8_t wire[EG_TOOL_PREFS_WIRE_SIZE],eg_tool_prefs_t *out)
{
    if(!wire || !out || wire[0]!='E' || wire[1]!='T')return EG_CONFIG_INVALID;
    if(wire[2]!=1)return EG_CONFIG_UNSUPPORTED;
    eg_tool_prefs_t v={.columns=wire[8],.rows=wire[9]};
    for(unsigned i=0;i<4;i++)v.disabled_addons|=(uint32_t)wire[4+i]<<(8u*i);
    if(wire[3]!=EG_TOOL_PREFS_WIRE_SIZE || wire[10] || wire[11] || !eg_tool_prefs_valid(v))
        return EG_CONFIG_INVALID;
    *out=v;return EG_CONFIG_LOADED;
}
